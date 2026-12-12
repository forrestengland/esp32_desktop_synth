#pragma once

#include <Arduino.h>

// midi pin definitions
#define MIDI_RX_PIN 16
#define MIDI_TX_PIN 41

int have_status = 0;
int have_data1 = 0;

uint8_t last_status_byte = 0;
uint8_t last_data1_byte = 0;

#define DIN_MIDI_DEBUG_MESSAGE_SIZE 128
char din_midi_debug_message[DIN_MIDI_DEBUG_MESSAGE_SIZE];

typedef void (*din_midi_note_callback)(uint8_t channel, uint8_t note, uint8_t vel);
typedef void (*din_midi_pitch_callback)(uint8_t channel, float value);
typedef void (*din_midi_control_callback)(uint8_t channel, uint8_t ccnum, uint8_t value);
typedef void (*din_midi_realtime_callback)(uint8_t message);

din_midi_note_callback din_midi_noteon_cbk = 0;
din_midi_pitch_callback din_midi_pitchbend_cbk = 0;
din_midi_control_callback din_midi_cc_cbk = 0;
din_midi_realtime_callback din_midi_realtime_cbk = 0;

void din_midi_set_control_callback(din_midi_control_callback cbk) {
  din_midi_cc_cbk = cbk;
}

void din_midi_set_noteon_callback(din_midi_note_callback cbk) {
  din_midi_noteon_cbk = cbk;
}

void din_midi_set_pitchbend_callback(din_midi_pitch_callback cbk) {
  din_midi_pitchbend_cbk = cbk;
}

void din_midi_set_realtime_callback(din_midi_realtime_callback cbk) {
  din_midi_realtime_cbk = cbk;
}

void din_midi_init() {
  Serial2.begin(31250, SERIAL_8N1, MIDI_RX_PIN, MIDI_TX_PIN);
}

int din_midi_available() {
  return Serial2.available();
}

unsigned char din_midi_read() {
  unsigned char midi_byte = Serial2.read();

  // 1. Real-time messages (0xF8-0xFF) never affect running status or data state
  if (midi_byte >= 0xF8) {
    if (din_midi_realtime_cbk) {
      switch (midi_byte) {
        case 0xF8: // MIDI Clock
        case 0xFA: // Start
        case 0xFB: // Continue
        case 0xFC: // Stop
          din_midi_realtime_cbk(midi_byte);
          break;
      }
    }
    return midi_byte;
  }

  // 2. Any other status byte (0x80-0xF7)
  if ((midi_byte & 0x80) != 0) {
    if (midi_byte >= 0xF0) {
      // System Common (0xF0-0xF7) clears running status per MIDI spec
      last_status_byte = 0;
      have_status = 0;
    } else {
      // Channel Voice/Mode status (0x80-0xEF) sets running status
      last_status_byte = midi_byte;
      have_status = 1;
    }
    have_data1 = 0;
    last_data1_byte = 0;
    return midi_byte;
  }

  // 3. Data byte (0x00-0x7F)
  if (!have_status) {
    return midi_byte; // Ignore orphaned data bytes before first status byte
  }

  uint8_t status_type = last_status_byte & 0xF0;
  uint8_t channel = last_status_byte & 0x0F;

  // Single-data-byte messages (Program Change 0xC0, Channel Aftertouch 0xD0)
  if (status_type == 0xC0 || status_type == 0xD0) {
    // Keep have_status = 1 for running status; ready for next byte
    have_data1 = 0;
    return midi_byte;
  }

  // Two-data-byte messages (0x80, 0x90, 0xA0, 0xB0, 0xE0)
  if (!have_data1) {
    last_data1_byte = midi_byte;
    have_data1 = 1;
  } else {
    uint8_t data1 = last_data1_byte;
    uint8_t data2 = midi_byte;

    // Reset ONLY data1 so running status remains active for the next pair
    have_data1 = 0;

    switch (status_type) {
      case 0x90: // Note On (velocity 0 is Note Off)
        if (din_midi_noteon_cbk) {
          din_midi_noteon_cbk(channel, data1, data2);
        }
        break;

      case 0x80: // Note Off
        if (din_midi_noteon_cbk) {
          din_midi_noteon_cbk(channel, data1, 0);
        }
        break;

      case 0xB0: // Control Change
        if (din_midi_cc_cbk) {
          din_midi_cc_cbk(channel, data1, data2);
        }
        break;

      case 0xE0: { // Pitch Bend
        uint16_t raw_bend = ((uint16_t)(data2 & 0x7F) << 7) | (data1 & 0x7F);
        int16_t signed_bend = (int16_t)raw_bend - 8192;
        float normalized_bend = (signed_bend >= 0)
          ? (signed_bend / 8191.0f)
          : (signed_bend / 8192.0f);

        if (din_midi_pitchbend_cbk) {
          din_midi_pitchbend_cbk(channel, normalized_bend);
        }
        break;
      }

      default:
        break;
    }
  }

  return midi_byte;
}

void din_midi_write(unsigned char data) {
  Serial2.write(data);
}

void din_midi_loop() {
  while (din_midi_available()) {
    din_midi_read();
  }
}
