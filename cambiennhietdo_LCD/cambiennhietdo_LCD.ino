#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

// ----- Cấu hình DHT -----
#define DHTPIN 13        // GPIO nối DATA của DHT
#define DHTTYPE DHT11   // đổi thành DHT11 nếu bạn dùng DHT11
DHT dht(DHTPIN, DHTTYPE);

// ----- Cấu hình LCD -----
const uint8_t I2C_ADDR = 0x27;   // địa chỉ LCD (thường 0x27)
LiquidCrystal_I2C lcd(I2C_ADDR, 16, 2);

// ----- Cấu hình I2C ESP32 -----
#define SDA_PIN 21
#define SCL_PIN 22

// ----- Thời gian đọc -----
unsigned long lastRead = 0;
const unsigned long interval = 2000; // đọc mỗi 2 giây

void setup() {
  Serial.begin(115200);

  // Khởi tạo I2C với SDA, SCL
  Wire.begin(SDA_PIN, SCL_PIN);

  // Khởi tạo LCD
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0,0);
  lcd.print("ESP32 + DHT22");

  // Khởi tạo DHT
  dht.begin();

  delay(1000);
  lcd.clear();
}

void loop() {
  unsigned long now = millis();
  if (now - lastRead >= interval) {
    lastRead = now;

    float h = dht.readHumidity();
    float t = dht.readTemperature(); // Celsius
    float f = dht.readTemperature(true); // Fahrenheit

    if (isnan(h) || isnan(t)) {
      Serial.println("DHT read failed!");
      lcd.setCursor(0,0);
      lcd.print("Sensor error   ");
      lcd.setCursor(0,1);
      lcd.print("Check wiring   ");
      return;
    }

    // In ra Serial để debug
    Serial.printf("Temp: %.1fC  Humidity: %.1f%%\n", t, h);

    // Hiển thị lên LCD
    lcd.setCursor(0,0);
    lcd.printf("T:%.1fC H:%.1f%%", t, h);

    lcd.setCursor(0,1);
    lcd.printf("RAS.Workaholics", f);
    //RAS.Workaholics
  }
}
