# Hardware guide

Reference setup: an **Arduino Nano clone** (ATmega328P, CH340 USB-serial, 16 MHz)
built and flashed from a **Raspberry Pi** (`avr-gcc`, `avrdude`, the user in the
`dialout` group).

## Toolchain

```sh
sudo apt install gcc-avr avr-libc avrdude
make avr-all                 # build every AVR app -> build/*.hex
make flash-heartbeat         # flash one (AVR_PORT=/dev/ttyUSB0 AVR_BAUD=57600)
```

## Flashing

```sh
avrdude -c arduino -p atmega328p -P /dev/ttyUSB0 -b 57600 -D -V -U flash:w:app.hex:i
```

- **Baud is 57600.** 115200 will *not* sync — this board carries the **old
  ATmegaBOOT bootloader**, not Optiboot.
- `-V` skips the verify read-back (the CH340 desyncs it even though the write is
  fine); confirm success by seeing `N bytes of flash written`.

## Nano pinout (essentials)

| Use | Pin |
|---|---|
| Console (USART0) | D0 RX / D1 TX → CH340 |
| On-board LED | D13 / PB5 |
| External interrupts | D2 / INT0, D3 / INT1 |
| Timer1 PWM | D9 / OC1A, D10 / OC1B |
| Timer2 PWM | D3 / OC2B, D11 / OC2A |
| ADC inputs | A0–A5 (also digital), A6/A7 (analog only) |
| I²C | A4 SDA / A5 SCL |
| SPI | D10 SS / D11 MOSI / D12 MISO / D13 SCK |

**Reserved by the firmware:** D0/D1 (console), D13 (LED), and **Timer0** (the
engine tick) — so **D5/D6 hardware PWM is unavailable**; use Timer1 (D9/D10).
PB6/PB7 are the crystal; PC6 is RESET.

## Observing serial

The CH340/kernel buffers a lot and survives reconnects, so **drain before you
read or flash**:

```python
import serial
s = serial.Serial("/dev/ttyUSB0", 57600, timeout=0.6)
while s.read(65536):   # drop stale backlog
    pass
# ...then read live, or close and flash
```

Without draining, reads look like a flood of duplicated lines and `avrdude` can
read the app's serial output as bogus sync bytes.

## Gotchas (learned the hard way)

### The queue-overflow brick
A handler that blocks long enough — e.g. a 6-line `printf` burst at ~4 ms/line —
while a high-rate tick ISR keeps enqueuing will overflow the 16-slot queue and
`cfl_panic`. **Fix:** the board tick is **100 Hz** (10 ms), giving ~10× headroom;
keep per-tick handlers short. (At the original 1 kHz this bit `while_verify`.)

### The watchdog brick
The panic hook resets via the watchdog. The **old ATmegaBOOT bootloader does not
disable a fast watchdog on boot**, so a short timeout re-resets the chip before
`avrdude` can sync — bricking it until a power cycle. **Fix:** the panic hook uses
`wdt_enable(WDTO_2S)` (> the bootloader's sync wait), so the app reaches
`cfl_board_init`'s `wdt_disable()` and self-recovers.

### Recovering a bricked board
If `avrdude` getsync returns `resp=0x00` and the board is silent, only a **power
cycle** clears it. Unplug/replug USB and flash a known-good hex during the
fresh power-on bootloader window:

```sh
# wait for the device to disappear then reappear, then flash immediately
while ls /dev/ttyUSB* >/dev/null 2>&1; do sleep 0.5; done      # unplug
while ! ls /dev/ttyUSB* >/dev/null 2>&1; do sleep 0.2; done    # replug
avrdude -c arduino -p atmega328p -P /dev/ttyUSB0 -b 57600 -D -V -U flash:w:build/heartbeat_avr.hex:i
```

### PWM safety
Don't jumper an **output** pin (e.g. D9 PWM) straight to GND — that's a short.
Use a scope, or an LED + ~330 Ω resistor.
