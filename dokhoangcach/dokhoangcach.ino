#include <LiquidCrystal.h>

// LCD 16x2 (4-bit mode)
const int RS = 6, EN = 7, D4 = 9, D5 = 10, D6 = 18, D7 = 19;
LiquidCrystal lcd(RS, EN, D4, D5, D6, D7);

// HC-SR04
#define TRIG 4
#define ECHO 5

long duration;
float distance;

void setup() {
  Serial.begin(115200);

  lcd.begin(16, 2);   // LCD 16x2
  lcd.print("HC-SR04 Ready");
  delay(1000);
  lcd.clear();

  pinMode(TRIG, OUTPUT);
  pinMode(ECHO, INPUT);
}

void loop() {
  // Gửi xung Trigger
  digitalWrite(TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG, LOW);

  // Đo thời gian Echo
  duration = pulseIn(ECHO, HIGH, 30000); // timeout 30ms

  // Tính khoảng cách (cm)
  distance = duration * 0.034 / 2;

  // Debug Serial
  Serial.print("Duration: ");
  Serial.print(duration);
  Serial.print(" us   Distance: ");
  Serial.print(distance);
  Serial.println(" cm");

  // Hiển thị LCD
  lcd.setCursor(0, 0);
  lcd.print("Distance:      ");
  lcd.setCursor(0, 1);
  if (distance == 0 || distance > 400) {
    lcd.print("Out ");
  } else {
    lcd.print(distance, 1);
    lcd.print("cm");
  }

  delay(500);
}
