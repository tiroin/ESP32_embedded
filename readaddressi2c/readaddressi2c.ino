#include <Wire.h>

void setup() {
  Serial.begin(115200);
  Serial.println("\nI2C Scanner cho ESP32-C3");

  // Khởi động I2C trên GPIO4 (SDA), GPIO5 (SCL)
  Wire.begin(4, 5);
}

void loop() {
  byte error, address;
  int nDevices = 0;

  Serial.println("Đang quét I2C...");

  for (address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    error = Wire.endTransmission();

    if (error == 0) {
      Serial.print("Thiết bị I2C tìm thấy tại địa chỉ 0x");
      if (address < 16) Serial.print("0");
      Serial.println(address, HEX);

      nDevices++;
    }
  }

  if (nDevices == 0) {
    Serial.println("Không tìm thấy thiết bị I2C nào\n");
  } else {
    Serial.println("Hoàn tất quét.\n");
  }

  delay(2000); // chờ 2 giây rồi quét lại
}
