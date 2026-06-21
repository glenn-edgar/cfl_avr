/*
 * cfl_main_adc_monitor_avr.c — ADC analog-input demo (bare Nano, NO external
 * parts needed).
 *
 * The ATmega328P has an ADC (input) but no DAC. This demo measures the supply
 * voltage with the classic no-wiring trick: sample the internal 1.1 V bandgap
 * referenced to AVcc, so VCC = 1.1 V * 1024 / adc. It prints VCC once a second
 * and uses a VERIFY node as a supply-window watchdog.
 *
 * Chain "supply_monitor" (auto_start):
 *   node 0  ONE_SHOT(sample_vcc)   — read ADC, compute mV, print
 *   node 1  VERIFY(check_window)   — continuous: in-band -> CONTINUE,
 *                                    out-of-band -> alarm + chain RESET
 *   node 2  TIME_DELAY(1000ms)     — one sample per second
 *   node 3  RESET_SELF             — loop
 *
 * Serial shows e.g. "VCC = 5006 mV (adc=225)" every second. (1.1 V is the
 * uncalibrated bandgap; absolute accuracy is +-10%, but it's a real ADC
 * conversion driven entirely through the chain-flow engine.)
 *
 * Build: `make adc-monitor-avr` / `make flash-adc_monitor`.
 */

#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include <avr/io.h>
#include <avr/pgmspace.h>
#include <util/delay.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"
#include "../include/cfl_board_atmega328.h"

/* USB-powered Nano sits near 5 V; flag a big sag or over-voltage. */
#define VCC_MIN_MV 4400
#define VCC_MAX_MV 5500

static uint16_t g_vcc_mv = 0;

static void adc_init(void)
{
    /* Reference = AVcc (REFS0); input channel = internal 1.1 V bandgap
     * (MUX[3:0] = 1110 on the ATmega328P). */
    ADMUX  = _BV(REFS0) | 0x0E;
    /* Enable ADC, prescaler /128 -> 125 kHz @ 16 MHz (within 50-200 kHz). */
    ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
    _delay_ms(2);   /* let the bandgap reference settle after selecting it */
}

static uint16_t adc_read(void)
{
    ADCSRA |= _BV(ADSC);
    loop_until_bit_is_clear(ADCSRA, ADSC);
    return ADC;     /* 10-bit; the macro reads ADCL then ADCH in order */
}

static cfl_status_t sample_vcc(cfl_engine_t* eng, uint8_t node_idx,
                               uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    (void)adc_read();                       /* discard first (post-settle) */
    uint16_t adc = adc_read();
    g_vcc_mv = adc ? (uint16_t)(1126400UL / adc) : 0;   /* 1.1*1024*1000/adc */
    printf_P(PSTR("VCC = %u mV  (adc=%u)\n"), g_vcc_mv, adc);
    return CFL_CONTINUE;
}

/* Continuous VERIFY: in-band -> CONTINUE; otherwise the engine RESETs the
 * chain (VERIFY maps any non-CONTINUE to RESET). */
static cfl_status_t check_window(cfl_engine_t* eng, uint8_t node_idx,
                                 uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data; (void)event_id;
    if (g_vcc_mv >= VCC_MIN_MV && g_vcc_mv <= VCC_MAX_MV) return CFL_CONTINUE;
    printf_P(PSTR("!! VCC %u mV OUT OF BAND [%u,%u] -> chain reset\n"),
             g_vcc_mv, VCC_MIN_MV, VCC_MAX_MV);
    return CFL_TERMINATE;
}

enum { FN_SAMPLE_VCC = 0, FN_CHECK_WINDOW = 1 };

static const cfl_user_fn_t adc_user_fns[] = {
    [FN_SAMPLE_VCC]   = sample_vcc,
    [FN_CHECK_WINDOW] = check_window
};

static const PROGMEM uint16_t adc_params[] = {
    1000   /* off 0: sample period (ms) */
};

#define NODE(kind, fn, count, off) \
    { (uint8_t)(kind), (fn), CFL_FN_NONE, (count), (off) }

static const PROGMEM cfl_node_desc_t adc_nodes[] = {
    NODE(CFL_KIND_ONE_SHOT,   FN_SAMPLE_VCC,   0, 0),
    NODE(CFL_KIND_VERIFY,     FN_CHECK_WINDOW, 0, 0),
    NODE(CFL_KIND_TIME_DELAY, CFL_FN_NONE,     1, 0),
    NODE(CFL_KIND_RESET_SELF, CFL_FN_NONE,     0, 0)
};

static const PROGMEM cfl_chain_desc_t adc_chains[] = {
    { 0, 4, 1, 0 }
};

static const cfl_module_t adc_module = {
    .chains        = adc_chains,
    .nodes         = adc_nodes,
    .params_pool   = adc_params,
    .user_fns      = adc_user_fns,
    .chain_count   = 1,
    .node_count    = 4,
    .user_fn_count = 2
};

#define N_CHAINS 1
#define N_NODES  4
static uint8_t  ce[(N_CHAINS + 7) / 8];
static uint8_t  ne[(N_NODES  + 7) / 8];
static uint8_t  ni[(N_NODES  + 7) / 8];
static uint16_t ns[N_NODES];

static cfl_engine_t engine = {
    .module           = &adc_module,
    .chain_enable     = ce,
    .node_enable      = ne,
    .node_initialized = ni,
    .node_scratch     = ns,
    .panic            = cfl_board_panic
};

int main(void)
{
    cfl_board_init("adc_monitor");
    adc_init();
    cfl_engine_init(&engine);
    cfl_board_run(&engine);   /* never returns */
    return 0;
}
