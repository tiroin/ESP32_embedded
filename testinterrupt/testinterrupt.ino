#define EXT_BUTTON_PIN 8   // nút bấm (kéo xuống GND khi nhấn)
#define LED_PIN 7      // LED (qua điện trở 220Ω)

volatile bool ledOn = false;

void IRAM_ATTR handleExtButton() {
  ledOn = !ledOn;   // đảo trạng thái LED
  digitalWrite(LED_PIN, ledOn ? HIGH : LOW);
  Serial.println(">>> Interrupt triggered!");   // Thông báo khi có ngắt
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("ESP32-C3 interrupt test start...");

  pinMode(EXT_BUTTON_PIN, INPUT_PULLUP);  // nút nhấn dùng pull-up
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  attachInterrupt(digitalPinToInterrupt(EXT_BUTTON_PIN), handleExtButton, FALLING);
}

void loop() {
  // main loop rảnh rỗi, không cần gì thêm
}
