/*
 * MIDI CC to CV/Gate Converter
 * ============================================================
 * Hardware:
 *   - 3x DAC8568 (8-channel, 16-bit SPI DAC) → 24 CV outputs (0–5 V)
 *   - Shift registers via Roxmux             → 16 gate/switch outputs (0 / 5 V)
 *   - MIDI input (Serial or SoftwareSerial)
 *
 * Pin assignment (Seeed XIAO RA4M1 / compatible):
 *   D8 = SCK, D9 = MISO, D10 = MOSI  ← hardware SPI, do NOT use as CS
 *   D0, D1, D2  → DAC8568 CS0, CS1, CS2
 *   D3, D4, D5  → 74HC595 DATA, CLOCK, LATCH
 *
 * Libraries required (install via Library Manager):
 *   - MIDI Library          (FortySevenEffects/arduino-MIDI-library)
 *   - ShiftRegister74HC595  (Timo Denk — search "ShiftRegister74HC595")
 *
 * Configuration:
 *   Edit the CONFIG section below to match your wiring and
 *   which MIDI channels / CC numbers map to which output.
 * ============================================================
 */

#include <MIDI.h>
#include <SPI.h>
#include <ShiftRegister74HC595.h>

// CV voltages CC number

#define EFFECT_POT1 41
#define EFFECT_POT2 42
#define EFFECT_POT3 43
#define EFFECT_MIX 44
#define NOISE_LEVEL 45
#define FILTER_LFO3 46
#define AMP_LFO3 47
#define EG_DEPTH 48

#define VCF_ATTACK 9
#define VCF_DECAY 10
#define VCF_SUSTAIN 11
#define VCF_RELEASE 12
#define VCA_ATTACK 13
#define VCA_DECAY 14
#define VCA_SUSTAIN 15
#define VCA_RELEASE 16

#define FILTER1_LEVEL 17
#define FILTER2_LEVEL 18
#define FILTER_CUTOFF 19
#define FILTER_RES 20
#define LFO3_RATE 21
#define LFO3_WAVE 22
#define VOLUME 23



// Switches CC number

#define FILTER_POLE 64
#define EG_INVERT 65
#define FILTER_LIN_LOG 66
#define AMP_LIN_LOG 67
#define FILTER_VELOCITY 68
#define AMP_VELOCITY 69
#define FILTER_LOOP_BIT1 70
#define FILTER_LOOP_BIT0 71

#define NOISE_SOURCE 72
#define AMP_LOOP_BIT1 73
#define AMP_LOOP_BIT0 74
#define VCF_ENV_PUNCH 75
#define AMP_ENV_PUNCH 76
#define LFO3_SYNC 77
// 78
// 79

#define FILTER_A 80
#define FILTER_B 81
#define FILTER_C 82
// 83
#define MULTIPLIER_BIT2 84
#define MULTIPLIER_BIT1 85
#define MULTIPLIER_BIT0 86
#define LFO3_ALT 87

// ============================================================
//  CONFIG — edit this section to match your setup
// ============================================================

// --- MIDI channels to listen on (1–16). Set MIDI_CHANNEL_B to
//     0 to disable the second channel.
static const uint8_t MIDI_CHANNEL_A = 10;
static const uint8_t MIDI_CHANNEL_B = 0;   // set to 0 to disable

// --- DAC8568 SPI chip-select pins (one per IC)
//     D8/D9/D10 are SCK/MISO/MOSI on this board — keep them free for SPI.
//     IC0 → CCs mapped to DAC channels 0–7
//     IC1 → CCs mapped to DAC channels 8–15
//     IC2 → CCs mapped to DAC channels 16–23
static const uint8_t DAC_CS_PINS[3] = { 0, 1, 2 };  // D0, D1, D2

// --- ShiftRegister74HC595 wiring (2 chips chained = 16 gate outputs)
//     Parameters: <number of chips> (data pin, clock pin, latch pin)
#define PIN_DATA   3     // D3 → pin 14 on 74HC595 (DS)
#define PIN_CLK    5     // D5 → pin 11 on 74HC595 (SH_CP)
#define PIN_LATCH  4     // D4 → pin 12 on 74HC595 (ST_CP)
// Wire 74HC595 pin 13 (OE, active LOW) to GND for always-enabled outputs.
// Wire 74HC595 pin 10 (MR, active LOW) to VCC to prevent spurious clears.

// --- DAC full-scale constants
//     CC value 127 maps to this DAC code, giving the target max voltage.
//     DAC8568 with internal 2.5V ref × gain 2 → 5V full scale = 65535.
#define DAC_5V0  65535          // 127 → 5.000 V
#define DAC_3V3  43253          // 127 → 3.300 V  (65535 × 3.3 / 5.0)
#define DAC_2V0  26214          // 127 → 2.000 V  (65535 × 2.0 / 5.0)

// --- CC → DAC output mapping
//     Each entry: { CC number, full-scale DAC code }
//     Use ccNumber 255 to leave a DAC channel unassigned.
struct DacMapping {
  uint8_t  ccNumber;
  uint16_t fullScale;
};

static const DacMapping CC_TO_DAC[24] = {
  /* ch  0 */  { EFFECT_POT1,    DAC_3V3 },
  /* ch  1 */  { EFFECT_POT2,    DAC_3V3 },
  /* ch  2 */  { EFFECT_POT3,    DAC_3V3 },
  /* ch  3 */  { EFFECT_MIX,     DAC_2V0 },
  /* ch  4 */  { NOISE_LEVEL,    DAC_2V0 },
  /* ch  5 */  { FILTER_LFO3,    DAC_2V0 },
  /* ch  6 */  { AMP_LFO3,       DAC_2V0 },
  /* ch  7 */  { EG_DEPTH,       DAC_5V0 },
  /* ch  8 */  { VCF_ATTACK,     DAC_5V0 },
  /* ch  9 */  { VCF_DECAY,      DAC_5V0 },
  /* ch 10 */  { VCF_SUSTAIN,    DAC_5V0 },
  /* ch 11 */  { VCF_RELEASE,    DAC_5V0 },
  /* ch 12 */  { VCA_ATTACK,     DAC_5V0 },
  /* ch 13 */  { VCA_DECAY,      DAC_5V0 },
  /* ch 14 */  { VCA_SUSTAIN,    DAC_5V0 },
  /* ch 15 */  { VCA_RELEASE,    DAC_5V0 },
  /* ch 16 */  { FILTER1_LEVEL,  DAC_5V0 },
  /* ch 17 */  { FILTER2_LEVEL,  DAC_5V0 },
  /* ch 18 */  { FILTER_CUTOFF,  DAC_5V0 },
  /* ch 19 */  { FILTER_RES,     DAC_3V3 },
  /* ch 20 */  { LFO3_RATE,      DAC_5V0 },
  /* ch 21 */  { LFO3_WAVE,      DAC_5V0 },
  /* ch 22 */  { VOLUME,         DAC_2V0 },
  /* ch 23 */  { 255,            DAC_5V0 },
};

// --- CC → Gate (switch) output mapping
//     Index 0–15 = gate output 0–15
//     Value = CC number that drives that gate.
//     CC value 0 → LOW (0 V), CC value 127 → HIGH (5 V).
//     Values in between are treated as HIGH if >= GATE_THRESHOLD.
static const uint8_t CC_TO_GATE[24] = {
  FILTER_POLE, EG_INVERT, FILTER_LIN_LOG, AMP_LIN_LOG, FILTER_VELOCITY, AMP_VELOCITY, FILTER_LOOP_BIT1, FILTER_LOOP_BIT0,
  NOISE_SOURCE, AMP_LOOP_BIT1, AMP_LOOP_BIT0, VCF_ENV_PUNCH, AMP_ENV_PUNCH, LFO3_SYNC, 78, 79,
  FILTER_A, FILTER_B, FILTER_C, 83, MULTIPLIER_BIT2, MULTIPLIER_BIT1, MULTIPLIER_BIT0, LFO3_ALT
};
static const uint8_t GATE_THRESHOLD = 64;   // CC >= this → gate HIGH

// ============================================================
//  DAC8568 driver
// ============================================================

// DAC8568 command bits (datasheet Table 1)
static const uint8_t DAC8568_CMD_WRITE_UPDATE = 0x03; // write & update channel

// Build a 32-bit SPI word for the DAC8568.
// channel: 0–7 (A–H)
// value:   0–65535 (16-bit)
static inline uint32_t dac8568Word(uint8_t channel, uint16_t value) {
  // Bits[31:28] = prefix 0000 (4-bit)
  // Bits[27:24] = command (WRITE_UPDATE = 0011)
  // Bits[23:20] = address (channel 0–7)
  // Bits[19: 4] = 16-bit data
  // Bits[ 3: 0] = feature bits (0 for normal operation)
  return ((uint32_t)DAC8568_CMD_WRITE_UPDATE << 24)
       | ((uint32_t)(channel & 0x07)         << 20)
       | ((uint32_t)(value)                  <<  4);
}

// Write one value to a DAC8568.
// dacIndex: 0–2 (which IC)
// channel:  0–7 (which channel on that IC)
// value:    0–65535
void dacWrite(uint8_t dacIndex, uint8_t channel, uint16_t value) {
  uint32_t word = dac8568Word(channel, value);

  digitalWrite(DAC_CS_PINS[dacIndex], LOW);
  SPI.transfer((word >> 24) & 0xFF);
  SPI.transfer((word >> 16) & 0xFF);
  SPI.transfer((word >>  8) & 0xFF);
  SPI.transfer( word        & 0xFF);
  digitalWrite(DAC_CS_PINS[dacIndex], HIGH);
}

// Set DAC channel by overall index (0–23) and a 16-bit value.
void dacSetChannel(uint8_t outputIndex, uint16_t value) {
  uint8_t dacIndex = outputIndex / 8;
  uint8_t channel  = outputIndex % 8;
  dacWrite(dacIndex, channel, value);
}

// Convert MIDI CC value (0–127) to a 16-bit DAC code.
// fullScale is the DAC code that corresponds to CC 127 on this channel.
static inline uint16_t ccToDacValue(uint8_t cc, uint16_t fullScale) {
  return (uint16_t)((uint32_t)cc * fullScale / 127UL);
}

// ============================================================
//  DAC8568 initialisation
// ============================================================

// DAC8568 internal reference control (command 0x08)
static const uint8_t DAC8568_CMD_INTREF = 0x08;

// Enable internal 2.5 V reference with ×2 gain → 5 V span.
// Set DAC_USE_INTERNAL_REF to false if you supply an external VREF.
static const bool DAC_USE_INTERNAL_REF = true;

void dacInit(uint8_t dacIndex) {
  if (DAC_USE_INTERNAL_REF) {
    // Feature byte 0x09: enable internal reference, gain = 2
    uint32_t word = ((uint32_t)DAC8568_CMD_INTREF << 24) | 0x000009UL;
    digitalWrite(DAC_CS_PINS[dacIndex], LOW);
    SPI.transfer((word >> 24) & 0xFF);
    SPI.transfer((word >> 16) & 0xFF);
    SPI.transfer((word >>  8) & 0xFF);
    SPI.transfer( word        & 0xFF);
    digitalWrite(DAC_CS_PINS[dacIndex], HIGH);
  }
  // Zero all channels on startup
  for (uint8_t ch = 0; ch < 8; ch++) {
    dacWrite(dacIndex, ch, 0);
  }
}

// ============================================================
//  Gate outputs — ShiftRegister74HC595
// ============================================================

// 2 chained 74HC595s = 16 outputs (pins 0–7 on chip 1, 8–15 on chip 2)
ShiftRegister74HC595<3> sr(PIN_DATA, PIN_CLK, PIN_LATCH);

// Set one gate output HIGH or LOW.
// gateIndex: 0–15
// state:     true = HIGH (5 V), false = LOW (0 V)
void gateSetBit(uint8_t gateIndex, bool state) {
  sr.set(gateIndex, state ? HIGH : LOW);
}

// ============================================================
//  MIDI activity LED
// ============================================================

#define LED_ON_MS 20   // how long the LED stays on per MIDI message

static unsigned long ledOffTime = 0;

void ledUpdate() {
  if (ledOffTime && millis() >= ledOffTime) {
    digitalWrite(LED_BUILTIN, LOW);
    ledOffTime = 0;
  }
}

void ledFlash() {
  digitalWrite(LED_BUILTIN, HIGH);
  ledOffTime = millis() + LED_ON_MS;
}



MIDI_CREATE_INSTANCE(HardwareSerial, Serial1, MIDI);

// ============================================================
//  CC lookup helpers
// ============================================================

// Find the DAC output index for a given CC number, or 255 if none.
uint8_t findDacForCC(uint8_t ccNumber) {
  for (uint8_t i = 0; i < 24; i++) {
    if (CC_TO_DAC[i].ccNumber == ccNumber) return i;
  }
  return 255;
}

// Find the gate output index for a given CC number, or 255 if none.
uint8_t findGateForCC(uint8_t ccNumber) {
  for (uint8_t i = 0; i < 24; i++) {
    if (CC_TO_GATE[i] == ccNumber) return i;
  }
  return 255;
}

// ============================================================
//  MIDI CC handler
// ============================================================

void handleControlChange(byte channel, byte ccNumber, byte ccValue) {
  ledFlash();

  // Filter by configured MIDI channel(s)
  bool channelMatch = (channel == MIDI_CHANNEL_A)
                   || (MIDI_CHANNEL_B != 0 && channel == MIDI_CHANNEL_B);
  if (!channelMatch) return;

  // --- Update DAC output if this CC is mapped
  uint8_t dacOut = findDacForCC(ccNumber);
  if (dacOut != 255) {
    dacSetChannel(dacOut, ccToDacValue(ccValue, CC_TO_DAC[dacOut].fullScale));
  }

  // --- Update gate output if this CC is mapped
  uint8_t gateOut = findGateForCC(ccNumber);
  if (gateOut != 255) {
    bool gateOn = (ccValue >= GATE_THRESHOLD);
    gateSetBit(gateOut, gateOn);
  }
}

// ============================================================
//  Arduino setup / loop
// ============================================================

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  // SPI
  SPI.begin();
  SPI.beginTransaction(SPISettings(20000000, MSBFIRST, SPI_MODE1));
  // DAC8568 uses SPI Mode 1 (CPOL=0, CPHA=1).
  // Some boards may need Mode 0 — check your DAC datasheet.

  // Chip-select pins — HIGH = deselected
  for (uint8_t i = 0; i < 3; i++) {
    pinMode(DAC_CS_PINS[i], OUTPUT);
    digitalWrite(DAC_CS_PINS[i], HIGH);
  }

  // Initialise all three DAC ICs
  for (uint8_t i = 0; i < 3; i++) {
    dacInit(i);
  }

  // All gates off on startup
  sr.setAllLow();

  // MIDI
  MIDI.begin(MIDI_CHANNEL_OMNI);   // receive all; we filter in the handler
  MIDI.setHandleControlChange(handleControlChange);

  // Optional: status LED or Serial debug
  // Serial.begin(115200);
  // Serial.println("MIDI CC → CV/Gate ready");
}

void loop() {
  MIDI.read();
  ledUpdate();
}
