#include <Arduino.h>

#define LED_PIN     2    
#define BUTTON_PIN  4   
#define POT_PIN     15   

volatile bool ledState = LOW;   
volatile unsigned long lastInterruptTime = 0;

const int freq = 5000;
const int channel = 0;
const int resolution = 8;

void IRAM_ATTR handleInterrupt() {
  unsigned long now = millis();
  if (now - lastInterruptTime > 200) {
    ledState = !ledState; 
    lastInterruptTime = now;
    Serial.println(ledState ? "LED ON" : "LED OFF");
  }
}

void setup() {
  Serial.begin(9600);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), handleInterrupt, FALLING);

  // cấu hình PWM
  ledcSetup(channel, freq, resolution);
  ledcAttachPin(LED_PIN, channel);
}

void loop() {
  int potValue = analogRead(POT_PIN); 
  
  
  
  int pwmValue = map(potValue, 0, 4095, 0, 255);  
  
  ledcWrite(channel, ledState ? pwmValue : 0);

  Serial.printf("Pot: %d -> PWM: %d\n", potValue, pwmValue);
  delay(50);
}
