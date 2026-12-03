#include <Arduino.h>
#include <math.h>

#include "din_midi.h"
#include "audio.h"
#include "pots.h"
#include "oled.h"
#include "encoders.h"
#include "buttons.h"
#include "usb_midi.h"
#include "midi_looper.h"

void on_enc_turn(int enc, int pos) {

	if (oled_current_screen() == screens_menu) {
		int item = oled_selected_menu() + pos;

		if (item < 0) item = 0;
		if (item >= MENU_ITEM_COUNT) item = MENU_ITEM_COUNT - 1;

		oled_set_selected_menu(item);
		return;
	}

	if (oled_current_screen() == screens_looper) {

		if (enc == 0) {
			looper_selected_item += pos;

			if (looper_selected_item < 0)
				looper_selected_item = 0;

			if (looper_selected_item > 3)
				looper_selected_item = 3;
		} else if (enc == 1) {
			if (looper_selected_item == 0) {
				looper_length_bars += pos;

				if (looper_length_bars < 1) looper_length_bars = 1;
				if (looper_length_bars > 4) looper_length_bars = 4;

				midi_looper_set_length(looper_length_bars);
			}
			else if (looper_selected_item == 1) {
				looper_tempo += pos;

				if (looper_tempo < 40) looper_tempo = 40;
				if (looper_tempo > 240) looper_tempo = 240;

				midi_looper_set_tempo(looper_tempo);
			}
		} 	
	} else if (oled_current_screen() == screens_midi) {

		if (enc == 0) {
			midi_selected_item = 0;
		}
		else if (enc == 1) {
			int new_source = midi_clock_source + pos;

			if (new_source < MIDI_CLOCK_INTERNAL)
				new_source = MIDI_CLOCK_INTERNAL;

			if (new_source > MIDI_CLOCK_EXTERNAL)
				new_source = MIDI_CLOCK_EXTERNAL;

			midi_looper_set_clock_source(new_source);
		}
	}
}

void on_enc_btn(int enc, int state) {

	// Only respond to button presses, not releases.
	if (state != LOW)
		return;

	if (oled_current_screen() == screens_menu) {

		if (enc == 0) {
			if (menu_selected == menu_item_scope) {
				oled_set_current_screen(screens_scope);
			}
			else if (menu_selected == menu_item_looper) {
				looper_selected_item = 0;
				oled_set_current_screen(screens_looper);
			} else if (menu_selected == menu_item_midi) {
				midi_selected_item = 0;
				oled_set_current_screen(screens_midi);
			}
		}

		return;
	}

	if (oled_current_screen() == screens_looper) {

		// Encoder 1 returns to the main menu.
		if (enc == 0) {
			oled_set_current_screen(screens_menu);
		}

		// Encoder 2 toggles the selected option.
		else if (enc == 1) {
			if (looper_selected_item == 2) {
				looper_metronome = !looper_metronome;
				midi_looper_set_metronome(looper_metronome);
			}
			else if (looper_selected_item == 3) {
				midi_looper_toggle_transport();
			}
		}
	} else if (oled_current_screen() == screens_midi) {
    if (enc == 0) {
        oled_set_current_screen(screens_menu);
    }
	} else if (enc == 0) {
		oled_set_current_screen(screens_menu);
	}
}

void on_din_noteon(uint8_t channel, uint8_t note, uint8_t vel) {
    audio_set_note(note, vel);  // Live monitoring
    midi_looper_record_note(channel, note, vel);
}

void on_din_pitchbend(uint8_t channel, float val) {
	audio_set_pitchbend(val);
}

uint32_t din_clock_count = 0;

/* void on_din_realtime(uint8_t message) {
    switch (message) {
    case 0xF8:
        din_clock_count++;

        // Print once per quarter note (24 clock pulses).
        if (din_clock_count % 24 == 0) {
            Serial.printf(
                "DIN MIDI CLOCK: beat %lu\n",
                din_clock_count / 24
            );
        }
        break;

    case 0xFA:
        din_clock_count = 0;
        Serial.println("DIN MIDI START");
        break;

    case 0xFB:
        Serial.println("DIN MIDI CONTINUE");
        break;

    case 0xFC:
        Serial.println("DIN MIDI STOP");
        break;
    }
		} */

void on_usb_noteon(uint8_t channel, uint8_t note, uint8_t vel) {
	Serial.printf("got usb note on %d %d\n", note, vel);
	audio_set_note(note, vel);
	midi_looper_record_note(channel, note, vel);
}

void on_usb_pitchbend(uint8_t channel, float val) {
	//	Serial.printf("got pitchbend: %f\n", val);
 	audio_set_pitchbend(val);
}

void on_usb_cc(uint8_t channel, uint8_t cc, uint8_t val) {
	Serial.printf("got usb midi cc %d %d\n", cc, val);
	if (cc == 1) {
		audio_set_lfo_pitch_depth((float)val / 127.0f);
	} else if (cc == 12) {
		audio_set_lfo_freq((float)val / 127.0f * 100.0f);
	} else if (cc == 13) {
		audio_set_lfo_filter_depth((float)val / 127.0f);
	} else if (cc == 14) {
		audio_set_env_filter_depth((float)val / 127.0f);
	} else if (cc == 7) {
		audio_set_amp((float)val / 127.0f);
	} else if (cc == 15) {
		audio_set_portamento((float)val / 127.0f);
	}
}

void on_din_cc(uint8_t channel, uint8_t ccnum, uint8_t val) {
	on_usb_cc(channel, ccnum, val);
}

void on_button(int button, int state) {
	Serial.printf("button %d: %d\n", button, state);
	//	audio_set_wavetable(state);
}

void on_pots(int pot, float value) {
	if (pot == 0) {
		audio_set_attack(1.0 - value);
	} else if (pot == 1) {
		audio_set_release(1.0 - value);
	} else if (pot == 2) {
		audio_set_cutoff((1.0 - value) * 10000.0f);
	} else if (pot == 3) {
		audio_set_resonance(1.0 - value);
	}
}

void setup() {

  Serial.begin(115200);

  Serial.println("ESP32-S3 MIDI test");

	midi_looper_init();
	midi_looper_set_tempo(looper_tempo);
	midi_looper_set_length(looper_length_bars);
	midi_looper_set_metronome(looper_metronome);	

	din_midi_init();

	Serial.println("DIN MIDI input ready");

	audio_start();

	pots_init();

	oled_init();

	encoders_init();

	buttons_init();

	usb_midi_init();

	din_midi_set_noteon_callback(on_din_noteon);
	din_midi_set_pitchbend_callback(on_din_pitchbend);
	din_midi_set_control_callback(on_din_cc);
	din_midi_set_realtime_callback(midi_looper_midi_clock_message);	

	usb_midi_set_noteon_callback(on_usb_noteon);
	usb_midi_set_pitchbend_callback(on_usb_pitchbend);
	usb_midi_set_control_callback(on_usb_cc);

	pots_set_callback(on_pots);
	buttons_set_callback(on_button);
	encoders_set_rotation_callback(on_enc_turn);
	encoders_set_button_callback(on_enc_btn);

	audio_set_attack(0.3f);
	audio_set_release(0.7f);
}

void loop() {
    midi_looper_loop();

    din_midi_loop();
    pots_loop();
    oled_loop();
    encoders_loop();
    buttons_loop();
    usb_midi_loop();
}
