#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "RTClib.h"

LiquidCrystal_I2C lcd(0x27, 16, 2); // LCD I2C địa chỉ 0x27
RTC_DS3231 rtc;

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.backlight();

  if (!rtc.begin()) {
    lcd.print("RTC not found!");
    while (1);
  }

  // ========================
  // CHỈ BẬT LẦN ĐẦU TIÊN ĐỂ SET GIỜ
  // Sau khi nạp đúng giờ thì comment lại để RTC chạy theo pin backup
  // ========================
  // rtc.adjust(DateTime(2025, 9, 18, 14, 20, 0)); 
  // Năm, Tháng, Ngày, Giờ, Phút, Giây
}

void loop() {
  DateTime now = rtc.now();

  // Hiển thị ngày/tháng/năm
  lcd.setCursor(0, 0);
  if (now.day() < 10) lcd.print('0');
  lcd.print(now.day());
  lcd.print('/');
  if (now.month() < 10) lcd.print('0');
  lcd.print(now.month());
  lcd.print('/');
  lcd.print(now.year());

  // Hiển thị giờ:phút:giây
  lcd.setCursor(0, 1);
  if (now.hour() < 10) lcd.print('0');
  lcd.print(now.hour());
  lcd.print(':');
  if (now.minute() < 10) lcd.print('0');
  lcd.print(now.minute());
  lcd.print(':');
  if (now.second() < 10) lcd.print('0');
  lcd.print(now.second());

  delay(1000);
}
