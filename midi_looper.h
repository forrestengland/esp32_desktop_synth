#pragma once

#include <Arduino.h>
#include "audio.h"

#define MIDI_LOOPER_MAX_EVENTS 1024

// MIDI Clock: 24 pulses per quarter note, 96 per 4/4 bar.
#define MIDI_CLOCK_PPQN 24UL
#define MIDI_CLOCK_TICKS_PER_BAR 96UL

// Each MIDI clock tick is divided into 256 timing units.
// This preserves timing between incoming MIDI clock pulses.
#define MIDI_LOOPER_TICK_SCALE 256UL

enum midi_looper_states {
    MIDI_LOOPER_STOPPED,
    MIDI_LOOPER_ARMED,
    MIDI_LOOPER_RECORDING,
    MIDI_LOOPER_PLAYING
};

enum midi_clock_sources {
    MIDI_CLOCK_INTERNAL,
    MIDI_CLOCK_EXTERNAL
};

static int midi_clock_source = MIDI_CLOCK_INTERNAL;

struct midi_looper_event {
    uint32_t time_q8;
    uint8_t channel;
    uint8_t note;
    uint8_t velocity;
};

static midi_looper_event looper_events[MIDI_LOOPER_MAX_EVENTS];

static bool looper_active_notes[128] = { false };
static uint8_t looper_active_note_channels[128] = { 0 };
static uint8_t looper_active_note_velocities[128] = { 0 };

static uint16_t looper_event_count = 0;
static uint16_t looper_play_index = 0;

static midi_looper_states looper_state = MIDI_LOOPER_STOPPED;

static uint8_t looper_bars = 4;
static uint16_t looper_bpm = 120;
static bool looper_metronome_enabled = true;

static uint32_t looper_clock_epoch = 0;
static uint32_t looper_record_start_q8 = 0;
static uint32_t looper_loop_length_q8 = 0;
static uint32_t looper_play_start_q8 = 0;
static uint32_t looper_play_cycle = 0;

static uint32_t looper_record_overflows = 0;
static uint32_t looper_last_beat = 0;

// External MIDI clock tracking.
static bool looper_external_running = false;
static bool looper_external_anchor_valid = false;

static uint32_t looper_external_position_q8 = 0;
static uint32_t looper_external_last_pulse_us = 0;
static uint32_t looper_external_pulse_interval_us = 20833;

// --------------------------------------------------
// Clock position
// --------------------------------------------------

static uint32_t midi_looper_clock_position_q8(uint32_t now) {

    if (midi_clock_source == MIDI_CLOCK_INTERNAL) {

        uint32_t elapsed = (uint32_t)(now - looper_clock_epoch);

        uint64_t position =
            (uint64_t)elapsed *
            looper_bpm *
            MIDI_CLOCK_PPQN *
            MIDI_LOOPER_TICK_SCALE;

        position /= 60000000ULL;

        return (uint32_t)position;
    }

    if (!looper_external_running ||
        !looper_external_anchor_valid) {
        return looper_external_position_q8;
    }

    uint32_t since_pulse =
        (uint32_t)(now - looper_external_last_pulse_us);

    uint32_t interval = looper_external_pulse_interval_us;

    if (interval == 0)
        return looper_external_position_q8;

    uint32_t fraction =
        (uint32_t)(((uint64_t)since_pulse *
                    MIDI_LOOPER_TICK_SCALE) / interval);

    // Never extrapolate more than one clock pulse.
    if (fraction > MIDI_LOOPER_TICK_SCALE)
        fraction = MIDI_LOOPER_TICK_SCALE;

    return looper_external_position_q8 + fraction;
}

// --------------------------------------------------
// Clock source settings
// --------------------------------------------------

static void midi_looper_set_clock_source(int source) {

    if (source != MIDI_CLOCK_INTERNAL &&
        source != MIDI_CLOCK_EXTERNAL) {
        return;
    }

    if (source == midi_clock_source)
        return;

    midi_clock_source = source;

    looper_last_beat = 0;

    if (source == MIDI_CLOCK_INTERNAL) {
        looper_clock_epoch = micros();
    }
    else {
        looper_external_running = false;
        looper_external_anchor_valid = false;
        looper_external_position_q8 = 0;
    }
}

// --------------------------------------------------
// Initialization and settings
// --------------------------------------------------

static void midi_looper_init() {

    looper_clock_epoch = micros();

    looper_event_count = 0;
    looper_play_index = 0;

    looper_record_start_q8 = 0;
    looper_loop_length_q8 = 0;
    looper_play_start_q8 = 0;
    looper_play_cycle = 0;

    looper_last_beat = 0;
    looper_state = MIDI_LOOPER_STOPPED;

    looper_external_running = false;
    looper_external_anchor_valid = false;
    looper_external_position_q8 = 0;
    looper_external_pulse_interval_us = 20833;

    if (looper_metronome_enabled &&
        midi_clock_source == MIDI_CLOCK_INTERNAL) {
        audio_metronome_trigger(true);
    }
}

static void midi_looper_set_tempo(uint16_t bpm) {

    if (bpm < 40) bpm = 40;
    if (bpm > 240) bpm = 240;

    looper_bpm = bpm;
}

static void midi_looper_set_length(uint8_t bars) {

    if (bars < 1) bars = 1;
    if (bars > 4) bars = 4;

    looper_bars = bars;
}

static void midi_looper_set_metronome(bool enabled) {
    looper_metronome_enabled = enabled;
}

// --------------------------------------------------
// Note handling
// --------------------------------------------------

static void midi_looper_clear_active_notes() {
    for (int note = 0; note < 128; note++) {
        looper_active_notes[note] = false;
    }
}

static void midi_looper_close_recorded_notes() {

    for (int note = 0; note < 128; note++) {

        if (!looper_active_notes[note])
            continue;

        // Add a note-off at the very end of the loop.
        if (looper_event_count < MIDI_LOOPER_MAX_EVENTS) {

            midi_looper_event &event =
                looper_events[looper_event_count++];

            event.time_q8 = looper_loop_length_q8 - 1;
            event.channel = looper_active_note_channels[note];
            event.note = note;
            event.velocity = 0;
        }

        // Also stop the live synth note.
        audio_set_note(note, 0);

        looper_active_notes[note] = false;
    }
}

static void midi_looper_stop_notes() {

    for (int note = 0; note < 128; note++) {
        audio_set_note(note, 0);
    }

    midi_looper_clear_active_notes();
}

// --------------------------------------------------
// Recording and playback
// --------------------------------------------------

static void midi_looper_start_playback(uint32_t now_q8) {

  if (looper_state == MIDI_LOOPER_RECORDING) {
    midi_looper_close_recorded_notes();
  }  

    if (looper_event_count == 0) {
        looper_state = MIDI_LOOPER_STOPPED;
        return;
    }

    looper_play_start_q8 = now_q8;
    looper_play_index = 0;
    looper_play_cycle = 0;

    looper_state = MIDI_LOOPER_PLAYING;
}

static void midi_looper_arm_recording() {

    if (looper_state == MIDI_LOOPER_PLAYING ||
        looper_state == MIDI_LOOPER_RECORDING ||
        looper_state == MIDI_LOOPER_ARMED) {
        return;
    }

    uint32_t now_q8 =
        midi_looper_clock_position_q8(micros());

    const uint32_t bar_length_q8 =
        MIDI_CLOCK_TICKS_PER_BAR * MIDI_LOOPER_TICK_SCALE;

    uint32_t phase = now_q8 % bar_length_q8;
    uint32_t wait = (phase == 0) ? 0 : bar_length_q8 - phase;

    looper_record_start_q8 = now_q8 + wait;

    looper_loop_length_q8 =
        bar_length_q8 * looper_bars;

    looper_event_count = 0;
    looper_play_index = 0;

    //    midi_looper_clear_active_notes();

    looper_state = MIDI_LOOPER_ARMED;
}

static void midi_looper_toggle_transport() {

    uint32_t now_q8 =
        midi_looper_clock_position_q8(micros());

    if (looper_state == MIDI_LOOPER_STOPPED) {
        midi_looper_arm_recording();
    }
    else if (looper_state == MIDI_LOOPER_ARMED) {
        looper_state = MIDI_LOOPER_STOPPED;
    }
    else if (looper_state == MIDI_LOOPER_RECORDING) {
        midi_looper_start_playback(now_q8);
    }
    else if (looper_state == MIDI_LOOPER_PLAYING) {
        looper_state = MIDI_LOOPER_STOPPED;
        midi_looper_stop_notes();
    }
}

// Call from the incoming MIDI note callback.
// Velocity zero represents note-off.
static void midi_looper_record_note(
    uint8_t channel,
    uint8_t note,
    uint8_t velocity
) {
    if (note >= 128)
        return;

    // Always track incoming note state.
    if (velocity > 0) {
        looper_active_notes[note] = true;
        looper_active_note_channels[note] = channel;
        looper_active_note_velocities[note] = velocity;
    }
    else {
        looper_active_notes[note] = false;
    }

    // Only record events while recording.
    if (looper_state != MIDI_LOOPER_RECORDING)
        return;

    if (midi_clock_source == MIDI_CLOCK_EXTERNAL &&
        !looper_external_running)
        return;

    if (looper_event_count >= MIDI_LOOPER_MAX_EVENTS) {
        looper_record_overflows++;
        return;
    }

    uint32_t now_q8 =
        midi_looper_clock_position_q8(micros());

    midi_looper_event &event =
        looper_events[looper_event_count++];

    event.time_q8 = now_q8 - looper_record_start_q8;
    event.channel = channel;
    event.note = note;
    event.velocity = velocity;
}

// --------------------------------------------------
// Metronome
// --------------------------------------------------

static void midi_looper_update_metronome(uint32_t now_q8) {

    if (!looper_metronome_enabled)
        return;

    const uint32_t beat_length_q8 =
        MIDI_CLOCK_PPQN * MIDI_LOOPER_TICK_SCALE;

    uint32_t current_beat = now_q8 / beat_length_q8;

    while (looper_last_beat < current_beat) {

        looper_last_beat++;

        // Beat 1 of every bar is accented.
        bool accent = (looper_last_beat % 4 == 0);

        audio_metronome_trigger(accent);
    }
}

// --------------------------------------------------
// Incoming DIN MIDI real-time messages
// --------------------------------------------------

static void midi_looper_midi_clock_message(uint8_t message) {

    if (midi_clock_source != MIDI_CLOCK_EXTERNAL)
        return;

    uint32_t now = micros();

    switch (message) {

    case 0xF8: // MIDI Clock

        if (!looper_external_running)
            break;

        if (looper_external_anchor_valid) {

            uint32_t interval =
                (uint32_t)(now - looper_external_last_pulse_us);

            // Reject implausible intervals.
            if (interval >= 1000 && interval <= 250000) {

                // Smooth timing jitter while following tempo changes.
                looper_external_pulse_interval_us =
                    (looper_external_pulse_interval_us * 3UL +
                     interval) / 4UL;
            }
        }

        looper_external_position_q8 +=
            MIDI_LOOPER_TICK_SCALE;

        looper_external_last_pulse_us = now;
        looper_external_anchor_valid = true;

        break;

    case 0xFA: // MIDI Start

        looper_external_position_q8 = 0;
        looper_external_running = true;
        looper_external_anchor_valid = true;
        looper_external_last_pulse_us = now;

        looper_last_beat = 0;

	if (looper_state == MIDI_LOOPER_ARMED) {
	  looper_record_start_q8 = 0;
	}
	else if (looper_state == MIDI_LOOPER_RECORDING) {
	  midi_looper_stop_notes();
	  looper_record_start_q8 = 0;
	  looper_event_count = 0;
	}
	else if (looper_state == MIDI_LOOPER_PLAYING) {
	  looper_play_start_q8 = 0;
	  looper_play_index = 0;
	  looper_play_cycle = 0;
	  midi_looper_stop_notes();
	}

        if (looper_metronome_enabled) {
            audio_metronome_trigger(true);
        }

        break;

    case 0xFB: // MIDI Continue

        looper_external_running = true;
        looper_external_anchor_valid = true;
        looper_external_last_pulse_us = now;

        looper_last_beat =
            midi_looper_clock_position_q8(now) /
            (MIDI_CLOCK_PPQN * MIDI_LOOPER_TICK_SCALE);

        break;

    case 0xFC: // MIDI Stop

        looper_external_position_q8 =
            midi_looper_clock_position_q8(now);

        looper_external_running = false;
        looper_external_anchor_valid = false;

        if (looper_state == MIDI_LOOPER_PLAYING) {
            midi_looper_stop_notes();
        }

        break;
    }
}

// --------------------------------------------------
// Main looper update
// --------------------------------------------------

static void midi_looper_loop() {

    uint32_t now = micros();

    // External transport Stop freezes the clock and looper.
    if (midi_clock_source == MIDI_CLOCK_EXTERNAL &&
        !looper_external_running) {
        return;
    }

    uint32_t now_q8 =
        midi_looper_clock_position_q8(now);

    midi_looper_update_metronome(now_q8);

    // Wait for the next bar boundary before recording.
    if (looper_state == MIDI_LOOPER_ARMED) {

      if ((int32_t)(now_q8 - looper_record_start_q8) >= 0) {

        looper_record_start_q8 = now_q8;
        looper_state = MIDI_LOOPER_RECORDING;

        // Capture notes already being held.
        for (int note = 0; note < 128; note++) {

	  if (looper_active_notes[note]) {

	    if (looper_event_count < MIDI_LOOPER_MAX_EVENTS) {

	      midi_looper_event &event =
		looper_events[looper_event_count++];

	      event.time_q8 = 0;
	      event.channel = looper_active_note_channels[note];
	      event.note = note;
	      event.velocity = looper_active_note_velocities[note];
	    }
	  }
        }
      }
    }    

    // Automatically finish after the selected number of bars.
    if (looper_state == MIDI_LOOPER_RECORDING) {

        uint32_t elapsed =
            now_q8 - looper_record_start_q8;

        if (elapsed >= looper_loop_length_q8) {
            midi_looper_start_playback(now_q8);
        }
    }

    if (looper_state != MIDI_LOOPER_PLAYING)
        return;

    if (looper_loop_length_q8 == 0)
        return;

    uint32_t elapsed =
        now_q8 - looper_play_start_q8;

    uint32_t cycle =
        elapsed / looper_loop_length_q8;

    uint32_t position =
        elapsed % looper_loop_length_q8;

    if (cycle != looper_play_cycle) {
        looper_play_cycle = cycle;
        looper_play_index = 0;
    }

    // Dispatch events whose scheduled time has arrived.
    while (looper_play_index < looper_event_count) {

        midi_looper_event &event =
            looper_events[looper_play_index];

        if (event.time_q8 > position)
            break;

        audio_set_note(event.note, event.velocity);
        looper_play_index++;
    }
}

// --------------------------------------------------
// Getters
// --------------------------------------------------

static midi_looper_states midi_looper_get_state() {
    return looper_state;
}

static uint16_t midi_looper_get_event_count() {
    return looper_event_count;
}

static uint32_t midi_looper_get_overflows() {
    return looper_record_overflows;
}
