#include <Arduino.h>

#define LED_PIN     2    
#define BUTTON_PIN  4   
#define POT_PIN     15   // Tránh xài ADC2 nếu bật WiFi

volatile bool ledState = LOW;   
volatile unsigned long lastInterruptTime = 0;

const int freq = 5000;
const int ledChannel = 0;
const int resolution = 8;  // 8-bit: 0-255 PWM

void IRAM_ATTR handleInterrupt() {
  unsigned long now = millis();
  if (now - lastInterruptTime > 200) {   // debounce 200ms
    ledState = !ledState; 
    lastInterruptTime = now;

    if (ledState)
      Serial.println("Led on");
    else
      Serial.println("Led off");
  }
}

void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);  
  Serial.begin(9600);

  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), handleInterrupt, FALLING);

  // PWM setup cho LED
  ledcAttach(LED_PIN, freq, resolution);
}

void loop() {
  int potValue = analogRead(POT_PIN);             
  int pwmValue = map(potValue, 0, 4095, 0, 255);  

  if (ledState) {
    // chỉ khi bật thì điều chỉnh độ sáng LED
    ledcWrite(ledChannel, pwmValue);
  } else {
    // nếu OFF thì tắt hẳn
    ledcWrite(ledChannel, 0);
  }

  Serial.print("Potentiometer: ");
  Serial.print(potValue);
  Serial.print(" -> PWM: ");
  Serial.println(pwmValue);

  delay(50);
}
