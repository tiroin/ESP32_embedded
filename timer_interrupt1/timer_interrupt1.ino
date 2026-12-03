#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

// ==== CONFIG ====
#define SDA_PIN 21
#define SCL_PIN 22
#define DHTPIN 15
#define DHTTYPE DHT11

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

// ==== OBJECTS ====
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
DHT dht(DHTPIN, DHTTYPE);

// ==== TIMER ====
hw_timer_t *timer0 = NULL;
volatile bool sampling_flag = false;

// ==== ISR ====
void IRAM_ATTR onTimer() {
  sampling_flag = true;
}

void setup() {
  Serial.begin(115200);
  Wire.begin(SDA_PIN, SCL_PIN);

  // OLED init
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("ko thay oled");
    while (true);
  }

  // DHT init
  dht.begin();
  Serial.println("DHT11 khoi tao...");

  // Màn hình khởi động
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("ESP32 + DHT11 READY");
  display.display();

  // ---- Timer init (2s) ----
  timer0 = timerBegin(1000000);          
  timerAttachInterrupt(timer0, &onTimer); 
  timerAlarm(timer0, 2000000, true, 0); 
}

void loop() {
  if (sampling_flag) {
    sampling_flag = false;
    sendSensor();
  }
}

void sendSensor() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();

  // Kiểm tra lỗi
  if (isnan(t) || isnan(h)) {
    Serial.println("ko doc duoc dht11");
    display.clearDisplay();
    display.setCursor(0, 0);
    display.println("DHT11 ERROR!");
    display.display();
    return;
  }

  // Hiển thị OLED
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("MOI TRUONG TRONG NHA:");
  display.printf("Nhiet do: %.1f C\n", t);
  display.printf("Do am: %.1f %%\n", h);

  if (t > 40 || h > 90) {
    display.setCursor(70, 44);
    display.println("ALERT!");
  }

  display.display();

  // In ra Serial
  Serial.println("===== DHT11 DATA =====");
  Serial.printf(" Nhiet do: %.1f °C\n", t);
  Serial.printf(" Do am: %.1f %%\n", h);
  Serial.println("======================\n");
}
