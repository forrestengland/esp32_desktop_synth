#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#include "midi_looper.h"

#define I2C_SDA 11
#define I2C_SCL 12
#define OLED_ADDRESS 0x3C

// ----------- screens ------------
enum oled_screens {
  screens_menu,
  screens_scope,
  screens_looper,
  screens_midi
};

oled_screens screen = screens_scope;

// ------------ menu -------------
enum menu_items {
  menu_item_scope,
  menu_item_synth,
  menu_item_looper,
  menu_item_midi
};

typedef struct {
  char * label;
} oled_menu_item;

int menu_selected = 0;

#define MENU_ITEM_COUNT 4

oled_menu_item menu_items[MENU_ITEM_COUNT] = {
  {"Scope"},
  {"Synth"},
  {"Looper"},
  {"MIDI"}
};

int looper_length_bars = 4;
int looper_tempo = 120;
bool looper_metronome = true;
int looper_selected_item = 0;

enum midi_clock_sources {
  MIDI_CLOCK_INTERNAL,
  MIDI_CLOCK_EXTERNAL
};

int midi_clock_source = MIDI_CLOCK_INTERNAL;
int midi_selected_item = 0;

Adafruit_SSD1306 display(128, 64, &Wire, -1, 400000UL, 400000UL);

int oled_selected_menu() {
  return menu_selected;
}

void oled_set_selected_menu(int item) {
  menu_selected = item;
}

oled_screens oled_current_screen() {
  return screen;
}

void oled_set_current_screen(oled_screens newscr) {
  screen = newscr;
}

void scanI2C() {
  Serial.println("I2C scan:");
  int found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  device at 0x%02X\n", addr);
      found++;
    }
  }
  if (!found) Serial.println("  nothing found, check SDA/SCL wiring and pull-ups");
}

void oled_init() {

  //  Wire.begin(I2C_SDA, I2C_SCL);
  //  Wire.setClock(400000);
  //  scanI2C();

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
    Serial.println("OLED init FAILED");
    while (true) delay(1000);
  }
  Serial.println("OLED init OK");

  // Static test: border, corner pixels, text
  display.clearDisplay();
  display.drawRect(0, 0, 128, 64, SSD1306_WHITE);
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(10, 10);
  display.print("OLED TEST");
  display.setCursor(10, 22);
  display.print("128x64 @ 0x3C");
  display.display();
  delay(2000);
}

void oled_draw_looper() {
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);

  display.setCursor(0, 0);
  display.print("MIDI LOOPER");

  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  const char* labels[] = {
    "Length",
    "Tempo",
    "Metronome",
    "Transport"
  };  

  char value[20];

  for (int i = 0; i < 4; i++) {
    int y = 13 + i * 11;

    // Keep your existing row highlighting and label drawing here.
    if (i == looper_selected_item) {
      display.fillRect(0, y, 128, 8, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else {
      display.setTextColor(SSD1306_WHITE);
    }
    display.setCursor(0, y);
    display.print(labels[i]);

    display.setCursor(88, y);

    if (i == 0) {
      snprintf(value, sizeof(value), "%d BAR", looper_length_bars);
    }
    else if (i == 1) {
      snprintf(value, sizeof(value), "%d", looper_tempo);
    }
    else if (i == 2) {
      snprintf(value, sizeof(value), "%s",
	       looper_metronome ? "ON" : "OFF");
    }
    else {
      switch (midi_looper_get_state()) {
      case MIDI_LOOPER_STOPPED:
	snprintf(value, sizeof(value), "READY");
	break;
      case MIDI_LOOPER_ARMED:
	snprintf(value, sizeof(value), "ARMED");
	break;
      case MIDI_LOOPER_RECORDING:
	snprintf(value, sizeof(value), "REC");
	break;
      case MIDI_LOOPER_PLAYING:
	snprintf(value, sizeof(value), "PLAY");
	break;
      }
    }

    display.print(value);
  }  
}

void oled_draw_midi() {
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);

  display.setCursor(0, 0);
  display.print("MIDI SETTINGS");

  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  const char* labels[] = {
    "Clock"
  };

  const char* clock_names[] = {
    "INTERNAL",
    "EXTERNAL"
  };

  for (int i = 0; i < 1; i++) {
    int y = 16 + i * 12;

    if (i == midi_selected_item) {
      display.fillRect(0, y, 128, 8, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else {
      display.setTextColor(SSD1306_WHITE);
    }

    display.setCursor(0, y);
    display.print(labels[i]);

    display.setCursor(75, y);
    display.print(clock_names[midi_clock_source]);
  }
}

void oled_loop() {

  display.clearDisplay();

  if (screen == screens_scope) {

    for (int x=0; x<128; x++) {
      int y = dispsamples[x] * 32 + 32;
      display.drawPixel(x, y, SSD1306_WHITE);
    }
    
  } else if (screen == screens_menu) {

    for (int m=0; m<MENU_ITEM_COUNT; m++) {
      if (m == menu_selected) {
	display.fillRect(0, m * 8, 128, 8, SSD1306_WHITE);
	display.setTextColor(SSD1306_BLACK);
      } else {
	display.setTextColor(SSD1306_WHITE);
      }
      display.setCursor(0, m * 8);
      display.print(menu_items[m].label);
    }
  } else if (screen == screens_looper) {

    oled_draw_looper();

  } else if (screen == screens_midi) {
    oled_draw_midi();
  }

  display.display();
}
