#include <Arduino.h>
#define ButtonPin 4
#define LedPin 5

void setup() {
  Serial.begin(9600);
  pinMode(ButtonPin, INPUT_PULLUP);
  pinMode(LedPin, OUTPUT);
}

void loop() {
  int buttonstate = digitalRead(ButtonPin);
  Serial.println(buttonstate);
  if(buttonstate == 0){
    digitalWrite(LedPin,1);
    Serial.println("Button Pressed");
    delay(500);
  }
  else{
    digitalWrite(LedPin,0);
  }
}

