#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>


#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET   -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);


#define DHTPIN 15
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);


#define MQ2_PIN 34
#define VCC 3.3     
#define ADC_RES 4095.0 
#define RL 10000.0     

// Timer
volatile bool sampling_flag = false;
hw_timer_t *timer0 = NULL;

float R0 = 1.0;  

void IRAM_ATTR onTimer() {
  sampling_flag = true;
}

float getMQ2Rs() {
  int adc = analogRead(MQ2_PIN);
  float vout = adc * (VCC / ADC_RES);
  float rs = RL * (VCC - vout) / vout;
  return rs;
}

// Tính ppm CO từ Rs/R0 (sử dụng công thức gần đúng log-log từ datasheet)
float getCOPPM(float rs_ro_ratio) {
  // từ datasheet MQ-2: đường cong CO xấp xỉ power-law
  // log(ppm) = a * log(Rs/R0) + b
  // ta lấy 2 điểm (tham khảo datasheet MQ-2):
  //   tại 100ppm CO => Rs/R0 ≈ 3.0
  //   tại 1000ppm CO => Rs/R0 ≈ 0.4
  float x1 = log10(100);   float y1 = log10(3.0);
  float x2 = log10(1000);  float y2 = log10(0.4);
  float a = (y2 - y1) / (x2 - x1);
  float b = y1 - a * x1;

  // ppm = 10 ^ ((log10(Rs/R0) - b) / a)
  float ppm = pow(10, (log10(rs_ro_ratio) - b) / a);
  return ppm;
}

void setup() {
  Serial.begin(115200);
  dht.begin();
  pinMode(MQ2_PIN, INPUT);

  // OLED
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("SSD1306 failed");
    for (;;);
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("DHT22 + MQ2 Ready");
  display.display();

  // Timer 2s
  timer0 = timerBegin(1000000);          
  timerAttachInterrupt(timer0, &onTimer); 
  timerAlarm(timer0, 2000000, true, 0);   

  // Hiệu chuẩn MQ-2 (cần làm trong không khí sạch)
  float rs = getMQ2Rs();
  R0 = rs / 9.8; // theo datasheet MQ-2: Rs/R0 ~ 9.8 ở không khí sạch
  Serial.printf("Calibration done. R0 = %.2f\n", R0);
}

void loop() {
  if (sampling_flag) {
    sampling_flag = false;

    float h = dht.readHumidity();
    float t = dht.readTemperature();
    float rs = getMQ2Rs();
    float ratio = rs / R0;
    float co_ppm = getCOPPM(ratio);

    // Serial
    Serial.printf("Temp: %.1fC  Hum: %.1f%%\n", t, h);
    Serial.printf("Rs=%.2f, Ratio=%.2f, CO=%.1f ppm\n", rs, ratio, co_ppm);

    // OLED
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println("MOI TRUONG TRONG NHA:");

    display.setTextSize(1);
    display.setCursor(0, 12);
    if (isnan(h) || isnan(t)) {
      display.println("DHT22 Err");
    } else {
      display.printf("T:%.0fC\n", t);
      display.printf("H:%.0f%%\n", h);
    }

    display.printf("CO:%.0fppm\n", co_ppm);

    if (co_ppm > 50) {
      display.setTextSize(1);
      display.setCursor(70, 44);
      display.println("alert");
    }

    display.display();
  }
}
