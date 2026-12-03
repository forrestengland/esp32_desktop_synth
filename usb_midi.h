#pragma once

#include <Arduino.h>
#include <math.h>

#include <ESP32_Host_MIDI.h>
#include <USBConnection.h>

USBConnection usbHost;
static uint64_t lastEventIndex = 0;

typedef void (*usb_midi_note_callback)(uint8_t channel, uint8_t note, uint8_t vel);
typedef void (*usb_midi_pitch_callback)(uint8_t channel, float value);
typedef void (*usb_midi_control_callback)(uint8_t channel, uint8_t cc, uint8_t val);

usb_midi_note_callback usb_midi_noteon_cbk = 0;
usb_midi_pitch_callback usb_midi_pitchbend_cbk = 0;
usb_midi_control_callback usb_midi_cc_cbk = 0;

void usb_midi_set_noteon_callback(usb_midi_note_callback cbk) {
  usb_midi_noteon_cbk = cbk;
}

void usb_midi_set_pitchbend_callback(usb_midi_pitch_callback cbk) {
  usb_midi_pitchbend_cbk = cbk;
}

void usb_midi_set_control_callback(usb_midi_control_callback cbk) {
  usb_midi_cc_cbk = cbk;
}

static bool wasConnected = false;
static uint32_t ignoreUntil = 0;

void usb_midi_process() {

  midiHandler.task();

  bool connected = usbHost.isConnected();
  if (connected && !wasConnected) {
    ignoreUntil = millis() + 500;          // settle window on every (re)connect
  } else if (!connected && wasConnected) {
    for (int n = 0; n < 128; n++) audio_note_off(n);   // avoid stuck notes on unplug
    audio_set_pitchbend(0.0f);
  }
  wasConnected = connected;

  const auto& queue = midiHandler.getQueue();
  for (const auto& ev : queue) {

    if (ev.index <= lastEventIndex) continue;
    
    lastEventIndex = ev.index;

    if (millis() < ignoreUntil) continue;  // still consumed, just not acted on

    // MIDI data bytes must have bit 7 clear; anything else is a parse error
    if (ev.noteNumber > 127 || ev.velocity7 > 127) continue;

    /*    static uint32_t firstEventMs = 0;
    uint32_t now = millis();
    if (firstEventMs == 0) firstEventMs = now;
    if (now - firstEventMs < 500) continue;   // discard enumeration noise     */

    Serial.printf("ev idx=%llu status=%02X note=%u vel=%u t=%lu\n",
		  (unsigned long long)ev.index, ev.statusCode,
		  ev.noteNumber, ev.velocity7, millis());    

    uint8_t status = ev.statusCode & 0xF0;

    if (status != 0x90 && status != 0x80 && status != 0xb0 && status != 0xe0) {
      continue;
    }

    int channel = (ev.statusCode & 0x0F) + 1;
    
    int note = ev.noteNumber;
    int velocity = ev.velocity7;

    if (status == 0x90) { // note on

      if (note < 0 || note > 127) {
	continue;
      }

      //      if (velocity > 0) {
	//      char str[128];
      //      sprintf(str, "usb midi note on: chan %d, note %d, vel %d\n",
      //	      channel, note, velocity);
      //      Serial.print(str);
      if (usb_midi_noteon_cbk) usb_midi_noteon_cbk(channel, note, velocity);
      
    } else if (status == 0x80) { // note off

      if (note < 0 || note > 127) {
	continue;
      }

      //      char str[128];
      //      sprintf(str, "usb midi note off: chan %d, note %d\n",
      //	      channel, note);
      //      Serial.print(str);
      if (usb_midi_noteon_cbk) usb_midi_noteon_cbk(channel, note, 0);
    } else if (status == 0xb0) { // control change
      int cc = ev.noteNumber;
      int val = ev.velocity7;
      if (usb_midi_cc_cbk) usb_midi_cc_cbk(channel, cc, val);
    } else if (status == 0xe0) { // pitch bend

      // ev.pitchBend14 is already decoded: 0 .. 16383 (center = 8192)
      int16_t signedBend = (int16_t)ev.pitchBend14 - 8192;

      // Normalize to -1.0f .. +1.0f for audio_set_pitchbend()
      float normalizedBend = (signedBend >= 0)
	? (signedBend / 8191.0f)
	: (signedBend / 8192.0f);

      // low 4 bits of status byte are midi channel
      //      int channel = ev.statusCode & 0x0F;

      // have complete pitch bend message.
      //	  snprintf(din_midi_debug_message, DIN_MIDI_DEBUG_MESSAGE_SIZE,
      //		   "din_midi: got pitch bend: channel %d, val %f\n", channel, normalized_bend);
      //	  Serial.print(din_midi_debug_message);

      if (usb_midi_pitchbend_cbk) {
	usb_midi_pitchbend_cbk(channel, normalizedBend);
      }
    }
  }
}

void usb_midi_loop() {
  usb_midi_process();
}

void usb_midi_init() {

  midiHandler.addTransport(&usbHost);
  usbHost.begin();
  midiHandler.begin();

  Serial.println("usb midi ready. Press a key on your MIDI keyboard.");
}
