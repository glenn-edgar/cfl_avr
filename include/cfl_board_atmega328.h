/*
 * cfl_board_atmega328.h — board-support layer for cfl_avr on an Arduino Nano
 * clone (ATmega328P, 16 MHz, CH340).
 *
 * This is the single chip-specific dependency for an AVR test app. A test
 * provides only its module table + user-fn bodies + engine RAM; the board
 * provides the clock/USART/timer/LED/panic glue and the pump loop:
 *
 *     int main(void) {
 *         cfl_board_init("my_test");      // LED, USART @57600 -> stdout, banner
 *         cfl_engine_init(&engine);
 *         cfl_board_run(&engine);         // 1 kHz tick, sei, never returns
 *     }
 *
 * Set `.panic = cfl_board_panic` in the engine struct to get the .noinit
 * crash-record + WDT-reset behavior.
 */
#ifndef CFL_BOARD_ATMEGA328_H
#define CFL_BOARD_ATMEGA328_H

#include "cfl_engine.h"

/* Bring up clock-implicit peripherals: LED (PB5/D13), USART0 @ 57600 8N1 as
 * stdout, and print a boot banner (reporting any prior panic from .noinit).
 * Does NOT enable interrupts. */
void cfl_board_init(const char* app_name);

/* Start the 1 kHz Timer0 tick, enable interrupts, and pump the engine forever
 * (each timer ISR pushes CFL_EVENT_TIME_TICK with data=1). Never returns. */
void cfl_board_run(cfl_engine_t* eng);

/* Engine panic hook: stash cause in a .noinit record, arm the WDT, reset. */
void cfl_board_panic(cfl_engine_t* eng, cfl_panic_code_t code, uint16_t arg);

/* LED helpers (PB5 / Arduino D13, active-high). */
void cfl_board_led_toggle(void);
void cfl_board_led_set(uint8_t on);

#endif /* CFL_BOARD_ATMEGA328_H */
