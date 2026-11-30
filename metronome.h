#pragma once
#include <Arduino.h>

#define DEFAULT_TEMPO 120.0f
#define PULSE_PER_BEAT 24

unsigned int sample_per_ppq = 0;

float metronome_tempo = 0.0f;
unsigned int metronome_sample = 0;
unsigned int metronome_beat_pulse = 0;
unsigned int metronome_beat = 0;
int metronome_trigger = 0;
float metronome_amp = 0.1f;
int metronome_audible = 0;

float metro_env = 0.0f;
float metro_env_dec = 0.0f;

void metronome_set_tempo(float t) {

  metronome_tempo = t;

  // calculate samples per pulse
  float samples_per_minute = SAMPLE_RATE * 60.0f;
  float samples_per_beat = samples_per_minute / metronome_tempo;
  sample_per_ppq = samples_per_beat * 24.0f;

  // calculate metronome envelope decay per sample
  metro_env_dec = 1.0f / samples_per_beat;
}

void metronome_init() {
  metronome_set_tempo(DEFAULT_TEMPO);
}

void metronome_update() {

  if (metronome_sample % sample_per_ppq == 0) {
    // time to update pulse
    metronome_beat_pulse++;
    if (metronome_beat_pulse >= PULSE_PER_BEAT) {
      metronome_beat++;
      metronome_beat_pulse = 0;
      metronome_trigger = 1;
    }
  }
  
  metronome_sample++;
}

float metronome_get_sample() {

  float s = 0.0f;

  if (metronome_trigger) {
    metronome_trigger = 0;
    metro_env = 1.0f;
  } else {
    metro_env -= metro_env_dec;
  }

  if (metronome_audible) {
    float noise = (float)random(0, RAND_MAX) / (float)RAND_MAX;
    s += noise * metro_env * metronome_amp;
  }

  return s;
}
