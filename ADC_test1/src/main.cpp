#include <Arduino.h>
#define bientro 4
int value;

void setup() {
  Serial.begin(9600);
  Serial.println("Begin");
}

void loop() {
  value = analogRead(bientro);
  Serial.print("value= ");
  Serial.println(value);
  delay(500);

}
