#include <Arduino.h>

const int LED = 10;
const int BUTTON = 3;

bool ledState = LOW;    
bool lastButton = HIGH;    

void setup() {
  Serial.begin(115200);
  Serial.println("Begin");
  pinMode(LED, OUTPUT);
  pinMode(BUTTON, INPUT_PULLUP); 
  digitalWrite(LED, ledState);
}

void loop() {
  int currentButton = digitalRead(BUTTON);

  if (lastButton == LOW && currentButton == HIGH) {
    // khi nhấn
    ledState = !ledState;        
    digitalWrite(LED, ledState);  
    Serial.println("button is pressed");
    Serial.println( (ledState) ? "ledon" : "ledoff" );
    delay(50); 
  }

  if (lastButton == HIGH && currentButton == LOW) {
    // khi thả
    Serial.println("button is released");
    delay(50); 
  }




  lastButton = currentButton;
}
