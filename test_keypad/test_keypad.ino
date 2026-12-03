#include <Wire.h>
#include "Keypad_I2C.h"
#include "Keypad.h"

// Địa chỉ I2C của PCF8574 (tùy module)
// Thường là 0x20 - 0x27 hoặc 0x38 - 0x3F
#define I2C_ADDR 0x20

const byte ROWS = 4; 
const byte COLS = 4;

char hexaKeys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};

byte rowPins[ROWS] = {0, 1, 2, 3}; // P0-P3
byte colPins[COLS] = {4, 5, 6, 7}; // P4-P7

Keypad_I2C keypad( makeKeymap(hexaKeys), rowPins, colPins, ROWS, COLS, I2C_ADDR );

void setup() {
  Serial.begin(115200);
  Wire.begin();
  keypad.begin( makeKeymap(hexaKeys) );

  Serial.println("=== TEST KEYPAD I2C PCF8574 ===");
}

void loop() {
  char key = keypad.getKey();

  if (key) {
    Serial.print("Key Pressed: ");
    Serial.println(key);
  }
}
