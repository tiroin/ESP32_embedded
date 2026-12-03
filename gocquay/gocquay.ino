#include <Keypad.h>
#include <ESP32Servo.h>

// Servo
Servo myServo;
#define SERVO_PIN 18  // Chân PWM servo

// Keypad 4x4
const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {21,19,17,16}; 
byte colPins[COLS] = {15,14,13,12}; 

Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);


String password = "1234";   
String inputPassword = "";  

void setup() {
  Serial.begin(115200);
  myServo.attach(SERVO_PIN);
  myServo.write(0); 
  Serial.println("Ready. Enter password:");
}

void loop() {
  char key = keypad.getKey();

  if (key) {
    if (key == '#') {  
      inputPassword = "";
      Serial.println("Cleared input!");
    }
    else if (key == '*') {
      if (inputPassword == password) {
        Serial.println("Password correct -> Servo unlocked!");
        myServo.write(90); 
        delay(3000);       
        myServo.write(0);  
        Serial.println("Servo locked again!");
      } else {
        Serial.println("Wrong password!");
      }
      inputPassword = ""; 
    }
    else {
      inputPassword += key;
      Serial.print("Key entered: ");
      Serial.println(key);
    }
  }
}
