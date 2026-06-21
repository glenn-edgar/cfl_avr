/*
 * cfl_board_atmega328.c — board-support layer (ATmega328P / Arduino Nano).
 *
 * The ONLY chip-specific file shared by the AVR test apps. Everything
 * Harvard/AVR-specific lives here:
 *   - Timer0 CTC @ 1 kHz  -> ISR pushes CFL_EVENT_TIME_TICK (1 ms/tick)
 *   - USART0 @ 57600 8N1  -> stdout for printf
 *   - LED on PB5 (D13)
 *   - Panic hook          -> stash cause in .noinit, arm WDT, reset
 *   - cfl_board_run()     -> sei + for(;;) { pump; sleep_idle; }
 */

#define F_CPU 16000000UL

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include <avr/sleep.h>
#include <avr/pgmspace.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"
#include "../include/cfl_board_atmega328.h"

/* ---- LED: Arduino on-board LED on PB5 (D13), active-HIGH ---- */
#define LED_DDR   DDRB
#define LED_PORT  PORTB
#define LED_BIT   PB5

/* ---- Panic crash record — survives reset in .noinit ---- */
#define CRASH_MAGIC 0xC7A5u
typedef struct {
    uint16_t magic;
    uint16_t code;
    uint16_t arg;
} crash_record_t;
static crash_record_t crash __attribute__((section(".noinit")));

/* Engine the tick ISR delivers events to (set by cfl_board_run). */
static cfl_engine_t* g_board_engine = 0;

void cfl_board_panic(cfl_engine_t* eng, cfl_panic_code_t code, uint16_t arg)
{
    (void)eng;
    crash.magic = CRASH_MAGIC;
    crash.code  = (uint16_t)code;
    crash.arg   = arg;
    /* 2 s, NOT a short timeout: this Nano carries the old ATmegaBOOT
     * bootloader (57600 baud), which does not disable a fast watchdog on boot.
     * A short timeout would re-reset the chip before the bootloader can sync,
     * bricking it until power-cycle. 2 s > the bootloader's sync wait, so the
     * app reaches cfl_board_init()'s wdt_disable() and recovers. */
    wdt_enable(WDTO_2S);
    for (;;) { }
}

/* ---- USART0 @ 57600 8N1, TX only ---- */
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
    uint16_t ubrr = (uint16_t)((F_CPU + 8UL * USART_BAUD) / (16UL * USART_BAUD) - 1UL);
    UBRR0H = (uint8_t)(ubrr >> 8);
    UBRR0L = (uint8_t)(ubrr & 0xFF);
    UCSR0B = _BV(TXEN0);
    UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);     /* 8N1 */
}

void cfl_board_led_toggle(void) { LED_PORT ^= _BV(LED_BIT); }
void cfl_board_led_set(uint8_t on)
{
    if (on) LED_PORT |=  _BV(LED_BIT);
    else    LED_PORT &= (uint8_t)~_BV(LED_BIT);
}

void cfl_board_init(const char* app_name)
{
    /* Disable any WDT left armed by a panic reset, before it bites again. */
    uint8_t mcusr = MCUSR;
    MCUSR &= (uint8_t)~_BV(WDRF);
    wdt_disable();

    LED_DDR |= _BV(LED_BIT);
    usart_init();
    stdout = &usart_stdout;

    if (crash.magic == CRASH_MAGIC) {
        printf_P(PSTR("\n[BOOT] cfl_avr %s: recovered from PANIC code=%u arg=%u (mcusr=0x%02x)\n"),
                 app_name, crash.code, crash.arg, mcusr);
        crash.magic = 0;
    } else {
        printf_P(PSTR("\n[BOOT] cfl_avr %s on ATmega328P (mcusr=0x%02x)\n"), app_name, mcusr);
    }
}

/* ---- Timer0: CTC @ 100 Hz. 16 MHz / 1024 / (155+1) = 100.16 Hz ---- *
 * 10 ms/tick: coarse enough that a blocking printf (~4 ms/line @57600) can
 * never outrun the queue drain, fine enough for the ms-scale demo delays.   */
#define TICK_MS 10
static void timer0_init(void)
{
    TCCR0A = _BV(WGM01);                          /* CTC mode (TOP = OCR0A) */
    OCR0A  = 155;                                 /* 156 counts @ 15625 Hz  */
    TIMSK0 = _BV(OCIE0A);
    TCCR0B = _BV(CS02) | _BV(CS00);              /* prescaler /1024         */
}

ISR(TIMER0_COMPA_vect)
{
    /* Already atomic — use the ISR-safe (no cli/sei) push. data = ms elapsed,
     * so TIME_DELAY params stay in milliseconds regardless of tick rate. */
    if (g_board_engine) cfl_send_event_isr(g_board_engine, CFL_EVENT_TIME_TICK, TICK_MS);
}

void cfl_board_run(cfl_engine_t* eng)
{
    g_board_engine = eng;
    timer0_init();
    sei();
    for (;;) {
        cfl_engine_pump(eng);
        set_sleep_mode(SLEEP_MODE_IDLE);
        sleep_mode();
    }
}
