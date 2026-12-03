#include <Wire.h>
#include <Keypad_I2C.h>
#include <Keypad.h>

#define I2CADDR 0x20  // Địa chỉ PCF8574 (scan để chắc chắn)

// Định nghĩa keypad 4x4
const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};

// Row = P0..P3, Col = P4..P7
byte rowPins[ROWS] = {0, 1, 2, 3};
byte colPins[COLS] = {4, 5, 6, 7};

// Tạo keypad qua PCF8574
Keypad_I2C kpd(makeKeymap(keys), rowPins, colPins, ROWS, COLS, I2CADDR, PCF8574);

void setup() {
  Serial.begin(115200);
  Wire.begin(4, 5);  // ESP32-C3: SDA=4, SCL=5
  kpd.begin();

  Serial.println("Keypad I2C sẵn sàng...");
}

void loop() {
  char key = kpd.getKey();
  if (key) {
    Serial.print("Phím bấm: ");
    Serial.println(key);
  }
}
