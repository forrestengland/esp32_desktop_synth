/* esp32 s3 polysynth with midi looper - Forrest England 2026 */

#include <Arduino.h>
#include <math.h>

// custom includes
#include "din_midi.h"
#include "audio.h"
#include "pots.h"
#include "oled.h"
#include "encoders.h"
#include "buttons.h"
#include "usb_midi.h"
#include "midi_looper.h"

// callback when an encoder is turned
void on_enc_turn(int enc, int pos) {

	// handle menu screen encoder turns
	if (oled_current_screen() == screens_menu) {
		
		int item = oled_selected_menu() + pos;

		if (item < 0) item = 0;
		if (item >= MENU_ITEM_COUNT) item = MENU_ITEM_COUNT - 1;

		oled_set_selected_menu(item);
		
		return;
	}

	// looper screen encoder turn handling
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
				
			} else if (looper_selected_item == 1) {
				
				looper_tempo += pos;

				if (looper_tempo < 40) looper_tempo = 40;
				if (looper_tempo > 240) looper_tempo = 240;

				midi_looper_set_tempo(looper_tempo);
				
			}
		}

		// midi screen encoder handling
	} else if (oled_current_screen() == screens_midi) {

		// only one item in the list for now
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

// encoder button press handling
void on_enc_btn(int enc, int state) {

	// Only respond to button presses, not releases.
	if (state != LOW)
		return;

	// menu screen encoder button press
	if (oled_current_screen() == screens_menu) {

		if (enc == 0) {
			
			if (menu_selected == menu_item_scope) {
				oled_set_current_screen(screens_scope);
			} else if (menu_selected == menu_item_looper) {
				looper_selected_item = 0;
				oled_set_current_screen(screens_looper);
			} else if (menu_selected == menu_item_midi) {
				midi_selected_item = 0;
				oled_set_current_screen(screens_midi);
			}
		}

		return;
	}

	// looper screen encoder button press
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

		// midi screen encoder button press
	} else if (oled_current_screen() == screens_midi) {
    if (enc == 0) {
        oled_set_current_screen(screens_menu);
    }
		// first encoder button goes to menu
	} else if (enc == 0) {
		oled_set_current_screen(screens_menu);
	}
}

// din midi note on callback - vel of 0 is note off
void on_din_noteon(uint8_t channel, uint8_t note, uint8_t vel) {
  //  Serial.printf("din note on: %d %d %d\n", channel, note, vel);
  audio_set_note(note, vel);  // Live monitoring
    //    midi_looper_record_note(channel, note, vel);
}

// din midi pitch bend callback
void on_din_pitchbend(uint8_t channel, float val) {
  audio_set_pitchbend(val);
}

// usb host midi note callback
void on_usb_noteon(uint8_t channel, uint8_t note, uint8_t vel) {
  //	Serial.printf("got usb note on %d %d\n", note, vel);
  audio_set_note(note, vel);
  //	midi_looper_record_note(channel, note, vel);
}

// usb host midi pitch bend callback
void on_usb_pitchbend(uint8_t channel, float val) {
  //	Serial.printf("got pitchbend: %f\n", val);
 	audio_set_pitchbend(val);
}

// usb midi control change callback
void on_usb_cc(uint8_t channel, uint8_t cc, uint8_t val) {
	//	Serial.printf("got usb midi cc %d %d\n", cc, val);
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

// din midi control change callback
void on_din_cc(uint8_t channel, uint8_t ccnum, uint8_t val) {
  on_usb_cc(channel, ccnum, val);
}

// other button / switch pressed. unused
void on_button(int button, int state) {
  //	Serial.printf("button %d: %d\n", button, state);
	//	audio_set_wavetable(state);
}

// callback when a potentiometer value changes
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

// initialization
void setup() {

	// start serial debugging console
  Serial.begin(115200);
  Serial.println("ESP32-S3 poly synth");

	// start midi looper 
  /*	midi_looper_init();
	midi_looper_set_tempo(looper_tempo);
	midi_looper_set_length(looper_length_bars);
	midi_looper_set_metronome(looper_metronome);	*/

	// start din midi
  din_midi_init();
  Serial.println("DIN MIDI input ready");

	// start i2s audio thread
  audio_start();

	// start pots
	//	pots_init();

	// start screen
	//	oled_init();

	// start encoders
	//	encoders_init();

	// start buttons. unused
	//	buttons_init();

	// start usb midi
  usb_midi_init();

	// set din midi event callbacks
  din_midi_set_noteon_callback(on_din_noteon);
  din_midi_set_pitchbend_callback(on_din_pitchbend);
  din_midi_set_control_callback(on_din_cc);
	//	din_midi_set_realtime_callback(midi_looper_midi_clock_message);	

	// set usb midi event callbacks
  usb_midi_set_noteon_callback(on_usb_noteon);
  usb_midi_set_pitchbend_callback(on_usb_pitchbend);
  usb_midi_set_control_callback(on_usb_cc);

	// set other control callbacks
	//	pots_set_callback(on_pots);
	//	buttons_set_callback(on_button);
	//	encoders_set_rotation_callback(on_enc_turn);
	//	encoders_set_button_callback(on_enc_btn);

  audio_set_attack(0.001f);
  audio_set_release(0.1f);
}

// main loop
void loop() {

	// process din midi messages
  din_midi_loop();
  usb_midi_loop();

	// check controls
	//	pots_loop();
	//	encoders_loop();
	//	buttons_loop();

	// process looper
	//	midi_looper_loop();

	// update screen
	//	oled_loop();
}
