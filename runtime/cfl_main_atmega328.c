/*
 * cfl_main_atmega328.c — first hardware bring-up of the cfl_avr engine on an
 * Arduino Nano clone (ATmega328P, CH340G, 16 MHz, 5 V).
 *
 * This is the ONLY chip-specific file. The engine (runtime/cfl_engine.c) and
 * all headers compile unchanged; everything Harvard/AVR-specific lives here:
 *
 *   - Timer0 CTC @ 1 kHz  -> ISR pushes CFL_EVENT_TIME_TICK (1 ms/tick)
 *   - USART0 @ 57600 8N1  -> stdout for printf("HB n")
 *   - LED on PB5 (D13)    -> toggled by the led_blink chain
 *   - Panic hook          -> stash cause in .noinit, arm WDT, reset
 *   - main()              -> init, sei, for(;;) { pump; sleep_idle; }
 *
 * Heartbeat program (two auto-start chains, driven by the 1 kHz tick):
 *   chain 0 "heartbeat" : ONE_SHOT(HB print) -> TIME_DELAY(1000ms) -> RESET_SELF
 *   chain 1 "led_blink" : ONE_SHOT(LED tog)  -> TIME_DELAY(250ms)  -> RESET_SELF
 * => "HB n" once per second, LED toggles at 2 Hz (250 ms half-period).
 *
 * Build/flash: see the AVR section of the Makefile (`make flash-heartbeat`).
 */

#define F_CPU 16000000UL

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include <avr/sleep.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"

/* ===========================================================================
 * Board pins — Arduino Nano: on-board LED on PB5 (digital D13), active-HIGH.
 * =========================================================================== */
#define LED_DDR   DDRB
#define LED_PORT  PORTB
#define LED_BIT   PB5

/* ===========================================================================
 * Panic crash record — survives reset in .noinit so we can report the cause
 * on the next boot. Lesson #13: queue overflow (and friends) must be loud.
 * =========================================================================== */
#define CRASH_MAGIC 0xC7A5u
typedef struct {
    uint16_t magic;
    uint16_t code;
    uint16_t arg;
} crash_record_t;
static crash_record_t crash __attribute__((section(".noinit")));

static void panic_hook(cfl_engine_t* eng, cfl_panic_code_t code, uint16_t arg)
{
    (void)eng;
    crash.magic = CRASH_MAGIC;
    crash.code  = (uint16_t)code;
    crash.arg   = arg;
    wdt_enable(WDTO_15MS);   /* shortest practical timeout -> fast reset */
    for (;;) { }             /* WDT fires; engine's own spin is never reached */
}

/* ===========================================================================
 * USART0 @ 57600 8N1, TX only — printf console.
 * =========================================================================== */
#define USART_BAUD 57600UL

static int usart_putc(char c, FILE* f)
{
    if (c == '\n') (void)usart_putc('\r', f);  /* CRLF for terminals */
    loop_until_bit_is_set(UCSR0A, UDRE0);
    UDR0 = (uint8_t)c;
    return 0;
}
static FILE usart_stdout = FDEV_SETUP_STREAM(usart_putc, NULL, _FDEV_SETUP_WRITE);

static void usart_init(void)
{
    /* Rounded UBRR for U2X=0: round((F_CPU / (16*baud)) - 1). */
    uint16_t ubrr = (uint16_t)((F_CPU + 8UL * USART_BAUD) / (16UL * USART_BAUD) - 1UL);
    UBRR0H = (uint8_t)(ubrr >> 8);
    UBRR0L = (uint8_t)(ubrr & 0xFF);
    UCSR0B = _BV(TXEN0);                   /* enable transmitter      */
    UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);    /* 8 data bits, no parity  */
}

/* ===========================================================================
 * User functions — the only bodies that differ from the Linux heartbeat test.
 * =========================================================================== */
static uint16_t g_hb_count = 0;

static cfl_status_t send_heartbeat(cfl_engine_t* eng, uint8_t node_idx,
                                   uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;  /* ONE_SHOT: INIT only */
    g_hb_count++;
    printf("HB %u\n", g_hb_count);
    return CFL_CONTINUE;
}

static cfl_status_t toggle_led(cfl_engine_t* eng, uint8_t node_idx,
                               uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    LED_PORT ^= _BV(LED_BIT);
    return CFL_CONTINUE;
}

/* ===========================================================================
 * Compiled program tables (PROGMEM) — heartbeat + led_blink.
 * =========================================================================== */
enum { FN_SEND_HEARTBEAT = 0, FN_TOGGLE_LED = 1 };

static const cfl_user_fn_t hb_user_fns[] = {
    [FN_SEND_HEARTBEAT] = send_heartbeat,
    [FN_TOGGLE_LED]     = toggle_led
};

static const PROGMEM uint16_t hb_params[] = {
    1000,  /* off 0: heartbeat period  (ms / TIME_TICK units) */
    250    /* off 1: LED half-period   (ms) -> 2 Hz toggle    */
};

static const PROGMEM cfl_node_desc_t hb_nodes[] = {
    /* chain 0 — heartbeat (nodes 0..2) */
    { CFL_KIND_ONE_SHOT,   FN_SEND_HEARTBEAT, CFL_FN_NONE, 0, 0 },
    { CFL_KIND_TIME_DELAY, CFL_FN_NONE,       CFL_FN_NONE, 1, 0 },
    { CFL_KIND_RESET_SELF, CFL_FN_NONE,       CFL_FN_NONE, 0, 0 },
    /* chain 1 — led_blink (nodes 3..5) */
    { CFL_KIND_ONE_SHOT,   FN_TOGGLE_LED,     CFL_FN_NONE, 0, 0 },
    { CFL_KIND_TIME_DELAY, CFL_FN_NONE,       CFL_FN_NONE, 1, 1 },
    { CFL_KIND_RESET_SELF, CFL_FN_NONE,       CFL_FN_NONE, 0, 0 }
};

static const PROGMEM cfl_chain_desc_t hb_chains[] = {
    /* first count auto_start _reserved */
    {  0,    3,    1,         0 },   /* heartbeat */
    {  3,    3,    1,         0 }    /* led_blink */
};

static const cfl_module_t hb_module = {
    .chains        = hb_chains,
    .nodes         = hb_nodes,
    .params_pool   = hb_params,
    .user_fns      = hb_user_fns,
    .chain_count   = 2,
    .node_count    = 6,
    .user_fn_count = 2
};

/* ===========================================================================
 * Engine RAM state — caller-owned bitmaps + scratch, sized to the module.
 * =========================================================================== */
#define N_CHAINS 2
#define N_NODES  6
static uint8_t  ce[(N_CHAINS + 7) / 8];
static uint8_t  ne[(N_NODES  + 7) / 8];
static uint8_t  ni[(N_NODES  + 7) / 8];
static uint16_t ns[N_NODES];

static cfl_engine_t engine = {
    .module           = &hb_module,
    .chain_enable     = ce,
    .node_enable      = ne,
    .node_initialized = ni,
    .node_scratch     = ns,
    .panic            = panic_hook
};

/* ===========================================================================
 * Timer0 — CTC @ 1 kHz. 16 MHz / 64 / (249+1) = 1000 Hz -> 1 ms per tick.
 * =========================================================================== */
static void timer0_init(void)
{
    TCCR0A = _BV(WGM01);              /* CTC mode (TOP = OCR0A)        */
    OCR0A  = 249;                     /* 250 counts @ 250 kHz = 1 kHz  */
    TIMSK0 = _BV(OCIE0A);            /* compare-A interrupt enable    */
    TCCR0B = _BV(CS01) | _BV(CS00);  /* prescaler /64 -> 250 kHz      */
}

ISR(TIMER0_COMPA_vect)
{
    /* Already in atomic context — use the ISR-safe (no cli/sei) push. */
    cfl_send_event_isr(&engine, CFL_EVENT_TIME_TICK, 1);
}

/* ===========================================================================
 * main
 * =========================================================================== */
int main(void)
{
    /* Disable the WDT left armed by a panic reset, before it bites again. */
    uint8_t mcusr = MCUSR;
    MCUSR &= (uint8_t)~_BV(WDRF);
    wdt_disable();

    LED_DDR |= _BV(LED_BIT);
    usart_init();
    stdout = &usart_stdout;

    if (crash.magic == CRASH_MAGIC) {
        printf("\n[BOOT] cfl_avr: recovered from PANIC code=%u arg=%u (mcusr=0x%02x)\n",
               crash.code, crash.arg, mcusr);
        crash.magic = 0;
    } else {
        printf("\n[BOOT] cfl_avr heartbeat on ATmega328P (mcusr=0x%02x)\n", mcusr);
    }

    cfl_engine_init(&engine);
    timer0_init();
    sei();

    for (;;) {
        cfl_engine_pump(&engine);
        /* Sleep until the next tick (or any) interrupt — keeps the queue
         * shallow and saves power. */
        set_sleep_mode(SLEEP_MODE_IDLE);
        sleep_mode();
    }
}
