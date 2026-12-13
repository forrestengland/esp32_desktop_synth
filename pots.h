#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_ADS1X15.h>

typedef void (*pots_callback)(int pot, float value);

pots_callback pots_cbk = 0;

#define I2C_SDA 11
#define I2C_SCL 12

Adafruit_ADS1115 ads;

int16_t minRaw[4] = {32767, 32767, 32767, 32767};
int16_t maxRaw[4] = {-32768, -32768, -32768, -32768};
float potval[4];

void pots_set_callback(pots_callback cbk) {
  pots_cbk = cbk;
}

/* void pots_init() {

  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(400000);

  if (!ads.begin(0x48)) {
    Serial.println("ADS1115 init FAILED (check wiring, ADDR pin to GND)");
    while (true) delay(1000);
  }

  ads.setGain(GAIN_ONE);
  ads.setDataRate(RATE_ADS1115_860SPS);
  Serial.println("ADS1115 OK. Sweep each pot fully, min/max are tracked.");
} */

void pots_init() {

  Wire.begin(I2C_SDA, I2C_SCL);

  Serial.println("I2C scan:");
  int found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  device at 0x%02X\n", addr);
      found++;
    }
  }
  if (!found) Serial.println("  nothing found, check SDA/SCL wiring and pull-up");

  // Pass &Wire explicitly so it uses your custom SDA/SCL pins
  if (!ads.begin(0x48, &Wire)) {
    Serial.println("ADS1115 init FAILED (check wiring, ADDR pin to GND)");
    while (true) delay(1000);
  }

  // Set the 400kHz clock AFTER ads.begin(), as begin() resets it to 100kHz
			     //  Wire.setClock(400000);

  ads.setGain(GAIN_ONE);
  ads.setDataRate(RATE_ADS1115_860SPS);
  Serial.println("ADS1115 OK. Sweep each pot fully, min/max are tracked.");
}

void pots_loop() {
  
  static uint32_t lastPrint = 0;
  int16_t raw[4];

  for (int ch = 0; ch < 4; ch++) {
    raw[ch] = ads.readADC_SingleEnded(ch);
    if (raw[ch] < minRaw[ch]) minRaw[ch] = raw[ch];
    if (raw[ch] > maxRaw[ch]) maxRaw[ch] = raw[ch];
  }

  if (millis() - lastPrint >= 20) {
    lastPrint = millis();

    for (int ch = 0; ch < 4; ch++) {
      float norm = constrain(raw[ch] / 26400.0f, 0.0f, 1.0f);
      if (potval[ch] != norm) {
	//	Serial.printf("P%d raw %5d (%.3f) [%5d..%5d]\n",
	//		      ch, raw[ch], norm, minRaw[ch], maxRaw[ch]);
	potval[ch] = norm;
	if (pots_cbk) pots_cbk(ch, norm);
	
      }
    }
  }
}
