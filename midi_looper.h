#pragma once

#include <Arduino.h>

#include "audio.h"

// Keep this buffer fixed-size: no heap allocation while recording.
#define MIDI_LOOPER_MAX_EVENTS 1024

enum midi_looper_states {
    MIDI_LOOPER_STOPPED,
    MIDI_LOOPER_ARMED,
    MIDI_LOOPER_RECORDING,
    MIDI_LOOPER_PLAYING
};

struct midi_looper_event {
    uint32_t time_us;
    uint8_t channel;
    uint8_t note;
    uint8_t velocity;
};

static midi_looper_event looper_events[MIDI_LOOPER_MAX_EVENTS];

static uint16_t looper_event_count = 0;
static uint16_t looper_play_index = 0;

static midi_looper_states looper_state = MIDI_LOOPER_STOPPED;

static uint8_t looper_bars = 4;
static uint16_t looper_bpm = 120;
static bool looper_metronome_enabled = true;

static uint32_t looper_clock_epoch = 0;
static uint32_t looper_record_start = 0;
static uint32_t looper_loop_duration = 0;
static uint32_t looper_play_start = 0;
static uint32_t looper_play_cycle = 0;

static uint32_t looper_record_overflows = 0;

static uint32_t looper_last_beat = 0;

static uint32_t midi_looper_bar_duration() {
    // Four beats per bar.
    return 60000000UL * 4UL / looper_bpm;
}

static void midi_looper_init() {
    looper_clock_epoch = micros();
    looper_event_count = 0;
    looper_play_index = 0;
    looper_last_beat = 0;
    looper_state = MIDI_LOOPER_STOPPED;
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

static void midi_looper_stop_notes() {
    // Release any notes that might have been left active.
    for (int note = 0; note < 128; note++) {
        audio_set_note(note, 0);
    }
}

static void midi_looper_start_playback(uint32_t now) {
    if (looper_event_count == 0) {
        looper_state = MIDI_LOOPER_STOPPED;
        return;
    }

    looper_play_start = now;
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

    uint32_t now = micros();
    uint32_t bar_duration = midi_looper_bar_duration();

    uint32_t elapsed = (uint32_t)(now - looper_clock_epoch);
    uint32_t phase = elapsed % bar_duration;
    uint32_t wait = (phase == 0) ? 0 : bar_duration - phase;

    looper_record_start = now + wait;
    looper_loop_duration = bar_duration * looper_bars;

    looper_event_count = 0;
    looper_play_index = 0;
    looper_state = MIDI_LOOPER_ARMED;
}

static void midi_looper_toggle_transport() {
    if (looper_state == MIDI_LOOPER_STOPPED) {
        midi_looper_arm_recording();
    }
    else if (looper_state == MIDI_LOOPER_ARMED) {
        looper_state = MIDI_LOOPER_STOPPED;
    }
    else if (looper_state == MIDI_LOOPER_RECORDING) {
        // Finish early and play what has been recorded.
        midi_looper_start_playback(micros());
    }
    else if (looper_state == MIDI_LOOPER_PLAYING) {
        looper_state = MIDI_LOOPER_STOPPED;
        midi_looper_stop_notes();
    }
}

// Call this from the existing DIN MIDI note callback.
// Velocity zero represents note-off.
static void midi_looper_record_note(
    uint8_t channel,
    uint8_t note,
    uint8_t velocity
) {
    if (looper_state != MIDI_LOOPER_RECORDING)
        return;

    if (looper_event_count >= MIDI_LOOPER_MAX_EVENTS) {
        looper_record_overflows++;
        return;
    }

    uint32_t now = micros();

    midi_looper_event &event = looper_events[looper_event_count++];

    event.time_us = (uint32_t)(now - looper_record_start);
    event.channel = channel;
    event.note = note;
    event.velocity = velocity;
}

static void midi_looper_update_metronome(uint32_t now) {
    uint32_t beat_duration = 60000000UL / looper_bpm;

    uint32_t elapsed = (uint32_t)(now - looper_clock_epoch);
    uint32_t current_beat = elapsed / beat_duration;

    while (looper_last_beat < current_beat) {
        looper_last_beat++;

        if (looper_metronome_enabled) {
            // Accent the first beat of every 4/4 bar.
            bool accent = (looper_last_beat % 4 == 0);
            audio_metronome_trigger(accent);
        }
    }
}

// Call frequently from the Arduino loop().
static void midi_looper_loop() {
  
    uint32_t now = micros();

    midi_looper_update_metronome(now);

    // Wait for the next bar boundary before recording.
    if (looper_state == MIDI_LOOPER_ARMED) {
        if ((int32_t)(now - looper_record_start) >= 0) {
            looper_record_start = now;
            looper_state = MIDI_LOOPER_RECORDING;
        }
    }

    // Automatically finish after the selected number of bars.
    if (looper_state == MIDI_LOOPER_RECORDING) {
        uint32_t elapsed = (uint32_t)(now - looper_record_start);

        if (elapsed >= looper_loop_duration) {
            midi_looper_start_playback(now);
        }
    }

    if (looper_state != MIDI_LOOPER_PLAYING)
        return;

    uint32_t elapsed = (uint32_t)(now - looper_play_start);
    uint32_t cycle = elapsed / looper_loop_duration;
    uint32_t position = elapsed % looper_loop_duration;

    // A new pass through the loop.
    if (cycle != looper_play_cycle) {
        looper_play_cycle = cycle;
        looper_play_index = 0;
    }

    // Dispatch every event whose scheduled time has arrived.
    while (looper_play_index < looper_event_count) {
        midi_looper_event &event = looper_events[looper_play_index];

        if (event.time_us > position)
            break;

        audio_set_note(event.note, event.velocity);
        looper_play_index++;
    }
}

static midi_looper_states midi_looper_get_state() {
    return looper_state;
}

static uint16_t midi_looper_get_event_count() {
    return looper_event_count;
}

static uint32_t midi_looper_get_overflows() {
    return looper_record_overflows;
}
