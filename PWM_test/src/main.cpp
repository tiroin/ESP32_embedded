#include <Arduino.h>
#define Led 2

const int freq = 5000;
const int resolution = 8; //0-16bit ( hỗ trợ 0-16 bit nma chỉ dùng 8 bit)
const int channel = 0; //0 - 15 (hỗ trợ 16 kênh PWM)

void setup() {
Serial.begin(9600);
ledcSetup(channel,freq,resolution); 
ledcAttachPin(Led,channel);
}

void loop() {
  for (int i = 0; i <= 255; i++) {
    ledcWrite(channel, i);
    delay(500);
  }
  for (int i = 255; i >= 0; i--) {
    ledcWrite(channel, i);
    delay(100);
  }
}

