#define led 10
void setup() {
  pinMode(led, OUTPUT);
  Serial.begin(9600);
  Serial.println("Begin");
}

void loop() {
  digitalWrite(led,1);
  delay(1000);
  digitalWrite(led,0);
  delay(1000);
  digitalWrite(led,1);
  delay(2000);
  digitalWrite(led,0);
  delay(2000);
  digitalWrite(led,1);
  delay(3000);
  digitalWrite(led,0);
  delay(3000);
}
