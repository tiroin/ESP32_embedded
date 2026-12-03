#include <Arduino.h>
#define hongngoai 2
#define led 4

unsigned long thoigian_bayh = 0;
unsigned long thoigian_gannhat = 0;
boolean startime = false;
boolean cochuyendong = false;

void IRAM_ATTR phathien() {
  digitalWrite(led, HIGH);
  startime = true;
  thoigian_gannhat = millis();
}

void setup() {
  Serial.begin(9600);
  pinMode(hongngoai, INPUT);   // bỏ INPUT_PULLUP
  pinMode(led, OUTPUT);
  digitalWrite(led, LOW);

  Serial.println("begin:");
  attachInterrupt(digitalPinToInterrupt(hongngoai), phathien, RISING);  
}

void loop() {
  thoigian_bayh = millis();

  if (digitalRead(hongngoai) == HIGH && !cochuyendong) {
    Serial.println("Có chuyển động");
    cochuyendong = true;
    delay(2000);
  }

  if (startime && (thoigian_bayh - thoigian_gannhat >= 5000)) {
    Serial.println("Hết chuyển động");
    startime = false;
    cochuyendong = false;
    digitalWrite(led, LOW);
    delay(2000);
  }
}
