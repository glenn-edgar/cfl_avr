/*
 * cfl_main_pwm_avr.c — PWM output (the only "analog-ish" out; the 328P has no DAC).
 *
 * Timer1 drives a 1.000 kHz PWM on D9/OC1A (PB1); a chain ramps the duty cycle
 * up and down on each engine TIME_TICK for a breathing-LED / scope sweep.
 *
 *   16-bit Fast PWM, mode 14 (TOP = ICR1):
 *     f_pwm = F_CPU / (prescaler * (1 + TOP)) = 16e6 / (1 * 16000) = 1000.0 Hz
 *     duty  = OCR1A / 16000   (0 = 0%, 16000 = 100%)
 *
 * Timer1 is free (Timer0 is the 100 Hz engine tick, Timer2 is unused). Probe
 * D9 with a scope; serial reports the duty each 200 ms.
 *
 *   chain "breathe" (auto_start): M_CALL(ramp_duty) — adjusts OCR1A every tick.
 *
 * Build: `make pwm-avr` / `make flash-pwm`.
 */

#include <avr/io.h>
#include <avr/pgmspace.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"
#include "../include/cfl_board_atmega328.h"

#define PWM_TOP   15999u    /* ICR1 -> 1.000 kHz                       */
#define PWM_FULL  16000u    /* OCR1A > TOP => 100% duty (output high)  */
#define STEP        160u    /* 100 ticks (1 s) each way -> 2 s breathe */

static uint16_t g_duty = 0;
static int8_t   g_dir  = 1;     /* +1 rising, -1 falling */
static uint8_t  g_div  = 0;     /* print divider         */

static void pwm_init(void)
{
    DDRB  |= _BV(PB1);                                  /* D9 / OC1A output     */
    ICR1   = PWM_TOP;                                   /* TOP -> 1.000 kHz     */
    OCR1A  = 0;                                         /* start at 0% duty     */
    TCCR1A = _BV(COM1A1) | _BV(WGM11);                  /* non-inv OC1A, fast   */
    TCCR1B = _BV(WGM13) | _BV(WGM12) | _BV(CS10);       /* mode 14, prescale /1 */
}

static cfl_status_t ramp_duty(cfl_engine_t* eng, uint8_t node_idx,
                              uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;

    if (event_id == CFL_EVENT_INIT) {
        printf_P(PSTR("PWM 1.000 kHz on D9 (OC1A); ramping duty 0..100%%\n"));
        return CFL_CONTINUE;
    }
    if (event_id != CFL_EVENT_TIME_TICK) return CFL_CONTINUE;

    if (g_dir > 0) {
        if (g_duty >= PWM_TOP - STEP) { g_duty = PWM_FULL; g_dir = -1; }
        else                           g_duty += STEP;
    } else {
        if (g_duty <= STEP)            { g_duty = 0;        g_dir =  1; }
        else                           g_duty -= STEP;
    }
    OCR1A = g_duty;                       /* double-buffered: updates at TOP */

    if (++g_div >= 20) {                  /* ~every 200 ms */
        g_div = 0;
        uint16_t pct = (uint16_t)((uint32_t)g_duty * 100u / PWM_FULL);
        printf_P(PSTR("duty = %u%%\n"), pct);
    }
    return CFL_CONTINUE;
}

enum { FN_RAMP_DUTY = 0 };

static const cfl_user_fn_t pwm_user_fns[] = {
    [FN_RAMP_DUTY] = ramp_duty
};

static const PROGMEM uint16_t pwm_params[] = {
    0   /* unused */
};

static const PROGMEM cfl_node_desc_t pwm_nodes[] = {
    { CFL_KIND_M_CALL, FN_RAMP_DUTY, CFL_FN_NONE, 0, 0 }
};

static const PROGMEM cfl_chain_desc_t pwm_chains[] = {
    { 0, 1, 1, 0 }   /* breathe — auto_start */
};

static const cfl_module_t pwm_module = {
    .chains        = pwm_chains,
    .nodes         = pwm_nodes,
    .params_pool   = pwm_params,
    .user_fns      = pwm_user_fns,
    .chain_count   = 1,
    .node_count    = 1,
    .user_fn_count = 1
};

#define N_CHAINS 1
#define N_NODES  1
static uint8_t  ce[(N_CHAINS + 7) / 8];
static uint8_t  ne[(N_NODES  + 7) / 8];
static uint8_t  ni[(N_NODES  + 7) / 8];
static uint16_t ns[N_NODES];

static cfl_engine_t engine = {
    .module           = &pwm_module,
    .chain_enable     = ce,
    .node_enable      = ne,
    .node_initialized = ni,
    .node_scratch     = ns,
    .panic            = cfl_board_panic
};

int main(void)
{
    cfl_board_init("pwm");
    pwm_init();
    cfl_engine_init(&engine);
    cfl_board_run(&engine);   /* never returns */
    return 0;
}
