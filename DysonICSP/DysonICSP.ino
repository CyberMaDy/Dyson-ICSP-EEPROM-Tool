/*
  Dyson ICSP EEPROM Tool v0.1.0 — Arduino Uno / PIC16LF1847
  Independent repair utility; not affiliated with Dyson or Microchip.
  Read-only by default. See README and docs/wiring.png before connecting.
  No bulk erase, program Flash, configuration-word writes, or arbitrary writes.
  Only supported repair profile: SV10 / 180207, PS1 V14.000.09.
*/
#include <Arduino.h>
#include <string.h>

const uint8_t PGC = 2, PGD = 3, T = 20;
const uint16_t EXPECTED_DEVICE_ID = 0x14A0, DEVICE_ID_MASK = 0x3FE0;
const uint8_t PATCH_A = 0x1E, PATCH_B = 0x1F;
const uint8_t VALUE_A = 0x00, VALUE_B = 0x7F;
const char PROFILE[] = "PS1 V14.000.09 \r";
uint8_t original[256], work[256];
bool haveBackup = false, staged = false, writeAttempted = false;
char input[12];
uint8_t inputLen = 0;
bool overflow = false;

void hexByte(uint8_t b) {
  if (b < 16) Serial.print('0');
  Serial.print(b, HEX);
}
void hexWord(uint16_t w) {
  hexByte(w >> 8);
  hexByte(w & 0xFF);
}

#ifndef HOST_TEST
// Open drain: low drives LOW, high releases to external pull-up.
// digitalWrite LOW before changing mode prevents internal 5 V pull-up.
void line(uint8_t pin, bool level) {
  digitalWrite(pin, LOW);
  pinMode(pin, level ? INPUT : OUTPUT);
}
void pulse() {
  line(PGC, true);
  delayMicroseconds(T);
  line(PGC, false);
  delayMicroseconds(T);
}
void command(uint8_t cmd) {
  for (uint8_t i = 0; i < 6; ++i) {
    line(PGD, (cmd >> i) & 1);
    pulse();
  }
  line(PGD, false);
  delayMicroseconds(T);
}
void sendFrame(uint16_t word) {
  // Start, 14 payload bits LSB-first, stop.
  uint16_t frame = (word & 0x3FFFu) << 1;
  for (uint8_t i = 0; i < 16; ++i) {
    line(PGD, (frame >> i) & 1);
    pulse();
  }
  line(PGD, false);
  delayMicroseconds(T);
}
uint16_t readWord(uint8_t cmd) {
  command(cmd);
  line(PGD, true);
  uint16_t word = 0;
  for (uint8_t i = 0; i < 16; ++i) {
    line(PGC, true);
    delayMicroseconds(T);
    if (i >= 1 && i <= 14 && digitalRead(PGD))
      word |= (uint16_t)1 << (i - 1);
    line(PGC, false);
    delayMicroseconds(T);
  }
  line(PGD, false);
  delayMicroseconds(T);
  return word;
}
bool checkID() {
  command(0x16);             // Reset address
  command(0x00);             // Load configuration (address 0x8000)
  sendFrame(0);
  for (uint8_t i = 0; i < 6; ++i) command(0x06);
  uint16_t id = readWord(0x04);
  command(0x16);
  Serial.print(F("Device ID: 0x"));
  hexWord(id);
  Serial.println();
  if ((id & DEVICE_ID_MASK) != EXPECTED_DEVICE_ID) {
    Serial.println(F("ERROR: PIC16LF1847 not detected. No write."));
    return false;
  }
  return true;
}
void seekEEPROM(uint8_t addr) {
  command(0x16);
  for (uint16_t i = 0; i < addr; ++i) command(0x06);
}
void readEEPROM(uint8_t *out) {
  seekEEPROM(0);
  for (uint16_t i = 0; i < 256; ++i) {
    out[i] = readWord(0x05) & 0xFF;
    if (i < 255) command(0x06);
  }
}

bool programByte(uint8_t addr, uint8_t oldValue, uint8_t value) {
  // Guard at the lowest write level as well.
  if (!((addr == PATCH_A && value == VALUE_A) ||
        (addr == PATCH_B && value == VALUE_B))) return false;
  seekEEPROM(addr);
  if ((readWord(0x05) & 0xFF) != oldValue) return false;
  command(0x03); // Load data EEPROM latch; NOT program memory
  sendFrame(value);
  command(0x08); // Internally timed erase/program, single EEPROM byte
  delay(10);
  return (readWord(0x05) & 0xFF) == value;
}
#else
// Test harness supplies transport; not included in Arduino build.
void line(uint8_t pin, bool level);
bool checkID();
void readEEPROM(uint8_t *out);
bool programByte(uint8_t addr, uint8_t oldValue, uint8_t value);
#endif

void printDump(const uint8_t *data) {
  for (uint16_t i = 0; i < 256; ++i) {
    if ((i & 15) == 0) { hexByte(i); Serial.print(F(": ")); }
    hexByte(data[i]);
    if ((i & 15) == 15) Serial.println();
    else Serial.print(' ');
  }
}
bool readTarget(uint8_t *out) {
  if (!checkID()) return false;
  readEEPROM(out);
  return true;
}
bool matchesOriginal() {
  return memcmp(work, original, sizeof original) == 0;
}
uint8_t proposed(uint8_t addr) {
  if (addr == PATCH_A) return VALUE_A;
  if (addr == PATCH_B) return VALUE_B;
  return original[addr];
}
bool matchesProposed(bool report) {
  bool ok = true;
  for (uint16_t i = 0; i < 256; ++i) {
    uint8_t expected = proposed(i);
    if (work[i] != expected) {
      ok = false;
      if (report) {
        Serial.print(F("Mismatch 0x")); hexByte(i);
        Serial.print(F(": expected ")); hexByte(expected);
        Serial.print(F(", read ")); hexByte(work[i]); Serial.println();
      }
    }
  }
  return ok;
}
void readCommand() {
  staged = false;
  // Do not overwrite the pre-write RAM backup after attempting a write.
  if (writeAttempted) {
    if (!readTarget(work)) return;
    Serial.println(F("BEGIN CURRENT")); printDump(work);
    Serial.println(F("END CURRENT"));
    if (haveBackup && matchesProposed(false))
      Serial.println(F("MATCH: proposed image"));
    return;
  }
  haveBackup = false;
  if (!readTarget(original) || !readTarget(work)) return;
  if (!matchesOriginal()) {
    Serial.println(F("ERROR: two reads differ; check ICSP power/wiring."));
    return;
  }
  // Reject all-00 / all-FF captures, even when both reads agree.
  bool allZero = true, allFF = true;
  for (uint16_t i = 0; i < 256; ++i) {
    if (original[i] != 0) allZero = false;
    if (original[i] != 0xFF) allFF = false;
  }
  if (allZero || allFF) {
    Serial.println(F("ERROR: blank/stuck data; no usable backup."));
    return;
  }
  haveBackup = true;
  Serial.println(F("BEGIN ORIGINAL")); printDump(original);
  Serial.println(F("END ORIGINAL"));
  Serial.println(F("READ OK: 256 bytes matched twice. Save this dump externally."));
}
void prepareCommand() {
  staged = false;
  if (writeAttempted || !haveBackup) {
    Serial.println(F("ERROR: need a successful R in a fresh session."));
    return;
  }
  if (memcmp(original, PROFILE, 16) != 0) {
    Serial.println(F("UNSUPPORTED EEPROM header. Read only; no correction."));
    return;
  }
  if (original[PATCH_A] == VALUE_A && original[PATCH_B] == VALUE_B) {
    Serial.println(F("Already matches correction. Nothing staged."));
    return;
  }
  // Known observed pre-repair values from hardware validation.
  // Other fault/state values are intentionally read-only until validated.
  if (original[PATCH_A] != 0x58 || original[PATCH_B] != 0x03) {
    Serial.println(F("UNVALIDATED starting bytes. Read only; no correction."));
    return;
  }
  staged = true;
  Serial.println(F("STAGED IN RAM ONLY:"));
  Serial.println(F("0x1E: 58 -> 00"));
  Serial.println(F("0x1F: 03 -> 7F"));
  Serial.println(F("Confirm physical PCB 180207, healthy/repaired cells, BMS,"));
  Serial.println(F("stable ICSP supply and saved external backup before W."));
  Serial.println(F("W = write + verify, C = cancel, P = preview."));
}
void writeCommand() {
  if (!haveBackup || !staged || writeAttempted) {
    Serial.println(F("ABORT: no staged correction or write already attempted."));
    return;
  }
  staged = false;
  for (uint8_t pass = 0; pass < 2; ++pass) {
    if (!readTarget(work) || !matchesOriginal()) {
      Serial.println(F("ABORT: target changed or read failed. No write."));
      return;
    }
  }
  writeAttempted = true;
  bool ok = programByte(PATCH_A, original[PATCH_A], VALUE_A);
  Serial.println(ok ? F("Verify 0x1E: OK") : F("Verify 0x1E: FAILED"));
  if (ok) {
    ok = programByte(PATCH_B, original[PATCH_B], VALUE_B);
    Serial.println(ok ? F("Verify 0x1F: OK") : F("Verify 0x1F: FAILED"));
  }
  // A transient read fault occurred in the first hardware test.
  // Allow extra READS only, with two consecutive complete matches required.
  uint8_t consecutive = 0;
  for (uint8_t pass = 0; pass < 4 && consecutive < 2; ++pass) {
    if (readTarget(work) && matchesProposed(true)) ++consecutive;
    else consecutive = 0;
  }
  if (ok && consecutive == 2) {
    Serial.println(F("WRITE COMPLETE: ALL 256 BYTES VERIFIED TWICE"));
    Serial.println(F("BEGIN VERIFIED")); printDump(work);
    Serial.println(F("END VERIFIED"));
  } else {
    Serial.println(F("WRITE/VERIFY FAILED. STOP; do not retry."));
    Serial.println(F("B = original backup; R = read target only."));
  }
}
void help() {
  Serial.println(F("Dyson ICSP EEPROM Tool v0.1.0 / Uno"));
  Serial.println(F("R read twice | I stage correction | W write + verify"));
  Serial.println(F("B original backup | P preview | C cancel | H help"));
  Serial.println(F("115200 baud / Newline. One command per line."));
}
void executeCommand(char c) {
  if (c >= 'a' && c <= 'z') c -= ('a' - 'A');
  switch(c) {
    case 'R': readCommand(); break;
    case 'I': prepareCommand(); break;
    case 'W': writeCommand(); break;
    case 'B':
      if (haveBackup) {
        Serial.println(F("BEGIN ORIGINAL")); printDump(original);
        Serial.println(F("END ORIGINAL"));
      } else Serial.println(F("No valid backup."));
      break;
    case 'P':
      if (!staged) { Serial.println(F("Nothing staged.")); break; }
      for (uint16_t i=0; i<256; ++i) work[i] = proposed(i);
      Serial.println(F("BEGIN PROPOSED")); printDump(work);
      Serial.println(F("END PROPOSED"));
      break;
    case 'C': staged = false; Serial.println(F("Cancelled.")); break;
    case 'H': case '?': help(); break;
    default: Serial.println(F("Unknown command. H for help."));
  }
}
void setup() {
  line(PGC, false); line(PGD, false);
  Serial.begin(115200); help();
}
void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (!overflow && inputLen == 1) {
        executeCommand(input[0]);
        // Never execute queued/pasted commands automatically.
        while (Serial.available()) Serial.read();
      } else if (inputLen || overflow)
        Serial.println(F("Send one command per line."));
      inputLen = 0; overflow = false;
    } else if (!overflow) {
      if (inputLen < sizeof input) input[inputLen++] = c;
      else overflow = true;
    }
  }
}
