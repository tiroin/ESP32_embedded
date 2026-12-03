#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ----- Cấu hình DHT -----
#define DHTPIN 13
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

void setup() {
  Serial.begin(115200);
  dht.begin();

  // Khởi tạo OLED
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { // 0x3C là địa chỉ I2C OLED
    Serial.println(F("SSD1306 allocation failed"));
    for(;;);
  }
  display.clearDisplay();
  display.setTextSize(2);             
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0,0);
  display.println("ESP32 + DHT11");
  display.display();  
  delay(2000);
}

void loop() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  display.clearDisplay();      // Xóa màn hình trước khi vẽ mới
  display.setTextSize(2);
  display.setCursor(0,0);

  if (isnan(h) || isnan(t)) {
    display.println("Sensor error!");
  } else {
    display.printf("Nhiet do: %.1f C\n", t);
    display.printf("Do am: %.1f %%", h);
  }

  display.display();           // Cập nhật hiển thị
  delay(2000);
}
