# Dyson ICSP EEPROM Tool

Independent Arduino Uno utility for inspecting the 256-byte data EEPROM of a PIC16LF1847 and preparing a **narrowly scoped, verified service correction** on compatible Dyson V8 SV10 battery controllers. It does not replace the original firmware, change configuration words, or implement a battery safety system.

> **Experimental repair tool, v0.1.0.** The earlier device-specific prototype was used successfully on a real SV10 / 180207-01/04 board (ID 0x14A3): both bytes verified and the blue status LEDs returned. The wiring diagram now reproduces the user-confirmed working prototype setup (Mini360, diode, 1 kΩ load). The generalized sketch has not yet been validated on hardware; the clamp is not a guaranteed regulator. Blue LEDs do not prove battery health. Use only after the actual fault has been diagnosed and repaired.

[Русская инструкция](README.ru.md) · [Wiring diagram](docs/wiring.svg)

![ICSP wiring](docs/wiring.png)

## Compatibility

| Target | Read | Correction |
|---|---|---|
| PIC16LF1847 with device ID family 0x14A0 (mask 0x3FE0) | Yes, if ICSP is stable | Only the profile below |
| Dyson V8 SV10 / PCB 180207, EEPROM header `PS1 V14.000.09 \r`, bytes 0x1E=58 and 0x1F=03 | Yes | Supported experimental profile |
| Other EEPROM headers, different initial values, other MCU families | No write | Not validated |

The header is **not** proof of the PCB revision. Inspect the physical board and confirm pin continuity. The community report also describes the two-byte correction on SV10 / 180207-02/01; this does not establish support for all firmware versions or all V8 batteries.

## Hardware

- Arduino Uno (ATmega328P), USB connection to the computer.
- Two 10 kΩ pull-ups, each connected to the verified **target** VDD (3.3 V).
- Stable external VPP source set to 8.6 V nominal, within the PIC programming range of 8.0–9.0 V.
- Mini360 adjustable buck module, input connected to the same 8.6 V bench PSU, output preset to 2.7–2.8 V.
- One diode (D1; exact part marking not recorded), cathode toward Mini360 OUT+, anode toward N8.
- One 1 kΩ resistor (R3) from Mini360 OUT+ to common ground; one switch in the VPP branch to N7.
- Target VDD approximately 3.3 V on this prototype, including when VPP is applied; it must never exceed 3.6 V.
- A multimeter and preferably an oscilloscope to verify supplies and signal margins.

| Uno / supply | PCB pad | Function |
|---|---|---|
| D2 | N3 | PGC / RB6 |
| D3 | N4 | PGD / RB7 |
| diode anode / pull-up rail | N8 | VDD (~3.3 V, measure) |
| bench PSU + via SW VPP | N7 | MCLR/VPP (8.6 V) |
| common ground | N9 | VSS |

### Prototype VDD clamp

Bench PSU + supplies both Mini360 IN+ and SW VPP; the switch output goes to N7. Mini360 IN−/OUT−, Uno GND, bench PSU − and N9 share the ground reference. With the module set to 2.7–2.8 V, D1 is connected **anode at N8, cathode at Mini360 OUT+**, and R3 (1 kΩ) loads OUT+ to ground. R1 and R2 (10 kΩ each) connect N8 to PGC and PGD, respectively.

When the board back-feeds N8, D1 can conduct into the loaded Mini360 output once N8 is roughly one forward diode drop above its output. This is a clamp, not a power supply for N8. R3 draws approximately 2.7–2.8 mA; a conventional buck converter is not assumed to sink additional reverse current. The clamp can lose regulation if board back-feed exceeds the available load current, and diode drop varies with current and temperature. Verify N8 and OUT+ with a meter and preferably an oscilloscope both before and after applying VPP; if either rises unexpectedly or N8 exceeds 3.6 V, stop. The exact diode part number was not recorded. Do not copy the arrangement onto unknown revisions without measuring. Use a qualified programmer/fixture if stable safe rails cannot be maintained.

The sketch emulates open-drain outputs with OUTPUT LOW and INPUT (high-Z); it never drives HIGH or enables internal pull-ups. **Never connect Uno 5 V to the PIC** or connect Uno 3.3 V to a live rail. The direct 3.3 V to 5 V AVR input connection worked on the prototype but its worst-case logic-high margin is not guaranteed. Verify actual levels or use a properly rated bidirectional open-drain level translator.

### Electrical and battery safety

A lithium-ion pack can deliver high short-circuit current even when the BMS output is off. Disconnect the original charger and vacuum. Use appropriate insulation and verified isolated bench supplies; do not short cells, bridge protection MOSFETs, or bypass a fuse. Do not work on a swollen, overheated, damaged or leaking pack. Follow the Microchip high-voltage entry/exit sequence and timing (DS41439A sections 4.1 and 8); Uno does not control VPP or VDD. Check that the actual rail remains in range during entry, reading and writing. Keep the programming supply stable; do not interrupt a write. If VPP/VDD cannot be independently controlled, use a qualified service fixture instead.

Before any correction, establish that the six cells and BMS are serviceable, including self-discharge, capacity, voltage sag, temperature monitoring and safety circuitry. A reset does not repair cells or certify the battery. Repeated lockouts indicate an unresolved issue. Never repeatedly reset a persistent fault. After service, restore insulation and enclosure, and use only the correct charger under observation.

## Commands

Open `DysonICSP/DysonICSP.ino` in Arduino IDE, select **Arduino Uno**, upload while disconnected from the target. Serial Monitor: **115200 baud, Newline**. One command per line. Keep the original backup externally before proceeding.

| Command | Action |
|---|---|
| `R` | Read ID + entire EEPROM twice, compare and print original backup. |
| `I` | Check supported profile, stage changes in RAM only; show proposed diff. |
| `W` | If staged: reread twice against backup, write only two allowed addresses, verify each and all 256 bytes twice. Confirms that you have repaired the underlying fault and saved the backup externally. |
| `B` | Print original RAM backup again, including after a write attempt. |
| `P` | Preview full proposed EEPROM (no write). |
| `C` | Cancel staged changes. |
| `H` | Command help. |

`I` does not write anything. After a successful `R`, copy **one complete BEGIN ORIGINAL / END ORIGINAL block** to a local text file. You may convert it to a raw binary with Python 3, without libraries:

```sh
python tools/dump_to_bin.py original.txt original.bin
```

The converter refuses incomplete/duplicate captures or overwriting an existing file. Preserve both the text and binary. RAM contents disappear on Uno reset/power loss. After W, R reads the current target without destroying the RAM backup. The sketch never automatically retries programming and has no bulk erase or arbitrary-write path. If verification fails, stop and retain the original backup and final log; a partial write is possible.

Example (illustrative, not a new hardware test):
```text
> R
Device ID: 0x14A3
BEGIN ORIGINAL
... 256 bytes ...
END ORIGINAL
READ OK: 256 bytes matched twice. Save this dump externally.
> I
STAGED IN RAM ONLY:
0x1E: 58 -> 00
0x1F: 03 -> 7F
> P
... proposed image ...
> W
Verify 0x1E: OK
Verify 0x1F: OK
WRITE COMPLETE: ALL 256 BYTES VERIFIED TWICE
```

The original 254 unaffected bytes must match. A previous hardware session showed a transient final-read fault (five FF bytes at the end); the new verification allows up to four full reads, requires two consecutive exact matches, and never repeats a write.

## Development and testing

The sketch is original implementation built around the PIC programming command specification: 6-bit LSB-first commands, 16-clock data frames, byte-addressed EEPROM and internally timed write. It uses no third-party Arduino libraries. The test harness uses synthetic data, not a real battery dump.

```sh
g++ -std=c++11 -Wall -Wextra -Werror -Itests tests/test.cpp -o /tmp/dyson-test
/tmp/dyson-test
arduino-cli core install arduino:avr
arduino-cli compile --fqbn arduino:avr:uno DysonICSP
```

Host tests and C++ syntax checking passed locally. The actual AVR build is configured in GitHub Actions but was not run locally (Arduino CLI/AVR toolchain unavailable). Hardware verification of this release is pending. Please provide PCB revision, header, MCU ID, measured VDD/VPP, wiring and anonymized serial log when reporting results. Do not post personal serial numbers or original private EEPROM dumps.

## References / credit

- [Microchip DS41439A — PIC16F/LF1847 programming specification](https://ww1.microchip.com/downloads/en/DeviceDoc/41439A.pdf)
- [kumdzio/PIC16LF1847arduino-programmer, issue #2](https://github.com/kumdzio/PIC16LF1847arduino-programmer/issues/2) — community report of the SV10 two-byte correction.
- [tinfever/FW-Dyson-BMS, issue #8](https://github.com/tinfever/FW-Dyson-BMS/issues/8) — SV10 board/pinout discussion.
- [dr-mark-roberts/open-dyson-battery](https://github.com/dr-mark-roberts/open-dyson-battery) — reverse-engineered board information.
- [Dyson V8 instructions](https://www.dyson.com/content/dam/dyson/maintenance/user-guides/en_anz/vacuums/V8_OPMAN_ANZ_X285-V8-ANIMAL.pdf) — manufacturer safety guidance.

MIT license for original project code and diagram; independent, not endorsed by Dyson or Microchip. Third-party resources remain under their own terms.
