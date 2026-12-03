#include <Wire.h>
#define I2C_SDA 4
#define I2C_SCL 5

void setup() {
  Serial.begin(115200);
  Wire.begin(I2C_SDA, I2C_SCL);
  Serial.println("Scanning I2C bus...");
  for (byte addr=1; addr<127; addr++){
    Wire.beginTransmission(addr);
    if (Wire.endTransmission()==0){
      Serial.print("Found device at 0x"); Serial.println(addr, HEX);
    }
  }
}

void loop(){}
