#include <Arduino.h>
#include <Wire.h>
#include <Keypad_I2C.h>
#include <Keypad.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>
#include "Store_flash.h"


#define I2C_SDA 4
#define I2C_SCL 5
#define I2CADDR 0x20  

LiquidCrystal_I2C lcd(0x27, 16, 2);


#define button 2
#define PIR_PIN 3
#define BUZZER_PIN 6 
 

const int SERVO_PIN = 10;  

const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {0, 1, 2, 3}; 
byte colPins[COLS] = {4, 5, 6, 7};
Keypad_I2C keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS, I2CADDR, PCF8574);

Servo lockServo;

String password;
String input = "";
const String pinReset = "0000"; // mã PIN reset

int attempts = 0;
const int maxAttempts = 10;
bool locked = false;

enum Mode { NORMAL, CHANGE_OLD, CHANGE_NEW };
Mode mode = NORMAL;

// ==== Biến debounce cho nút ====
unsigned long lastDebounceTime = 0;
unsigned long debounceDelay = 20; // ms
int lastButtonState = HIGH;
int buttonState;

// ==== PIR logic ====
bool waitForPerson = false;
bool personDetected = false;
unsigned long pirTriggerTime = 0;
unsigned long pirDelay = 3000;

// ==== thêm biến đóng tự động ====
unsigned long openTime = 0;           // thời điểm cửa mở
const unsigned long autoCloseTime = 10000; 
int countdownTime = 10; 

void handleKey(char key);
void openLock();
void resetInput();
void autoCloseIfNoPerson();
void beepError();

void setup() {
  Serial.begin(115200);

  // Khởi tạo EEPROM/Flash
  initStorage();
  password = loadPassword(); 
  Serial.print("Password dang luu trong flash: ");
  Serial.println(password);

  // LCD
  Wire.begin(I2C_SDA, I2C_SCL);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0,0);
  lcd.print("Nhap mat khau:");

  // Keypad
  keypad.begin();

  // Servo
  lockServo.attach(SERVO_PIN);
  lockServo.write(80); 

  // Nút
  pinMode(button, INPUT_PULLUP);

  // PIR
  pinMode(PIR_PIN, INPUT);

  //Loa
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);


}

// ==== Vòng lặp chính ====
void loop() {
  char key = keypad.getKey();
  if (key) handleKey(key);

  // xử lý nút mở cửa
  int reading = digitalRead(button);
  if (reading != lastButtonState) {
    lastDebounceTime = millis();
  }
  if ((millis() - lastDebounceTime) > debounceDelay) {
    if (reading != buttonState) {
      buttonState = reading;
      if (buttonState == LOW && !waitForPerson) {
        Serial.println("Button pressed -> Mo khoa");
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("Mo cua bang nut");
        openLock();
        resetInput();
      }
    }
  }
  lastButtonState = reading;

  // xử lý PIR sau khi mở cửa
  if (waitForPerson) {
    int pirState = digitalRead(PIR_PIN);

    if (pirState == HIGH && !personDetected) {
      personDetected = true;
      pirTriggerTime = millis();
      Serial.println("PIR: Da phat hien nguoi di vao");
    }

    if (personDetected) {
  unsigned long elapsed = millis() - pirTriggerTime;
  int remaining = 3 - (elapsed / 1000);  // đếm ngược 3s

  // chỉ in khi số giây thay đổi
  static int lastRemaining = -1;
  if (remaining != lastRemaining && remaining >= 0) {
    lcd.setCursor(0,0);
    lcd.print("Nguoi da vao   ");   // in 1 lần
    lcd.setCursor(0,1);
    lcd.print("Dong sau: ");
    lcd.print(remaining);
    lcd.print("s   ");             // thêm space để xóa ký tự cũ
    lastRemaining = remaining;
  }

  if (elapsed >= 3000) {
    Serial.println("PIR: Dong cua sau khi nguoi da vao");
    lockServo.write(80);  // đóng cửa
    waitForPerson = false;
    personDetected = false;
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("Cua da dong");
    delay(1000);
    resetInput();
  }
}
  }

  // kiểm tra nếu không có người -> cho phép đóng bằng nút
  autoCloseIfNoPerson();
}


// ==== Các hàm phụ ====
void resetInput() {
  input = "";
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Nhap mat khau:");
}

void openLock() {
  lockServo.write(180); // mở cửa
  delay(3000);
  lockServo.write(80 );  // khóa lại
}

void openLock_PIR() {
  lockServo.write(180); // mở cửa
  Serial.println("Cua mo, cho PIR xac nhan...");
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Mo cua, vui long");
  lcd.setCursor(0,1);
  lcd.print("Di vao...");

  waitForPerson = true;
  personDetected = false;
  openTime = millis();  // ghi nhận thời điểm cửa mở
  countdownTime = 10;   // reset lại bộ đếm ngược
}

void checkPassword() {
  lcd.clear();
  if (input == password) {
    lcd.setCursor(0,0);
    lcd.print("Mat Khau Dung");
    Serial.println("OPEN");
    openLock_PIR();
    attempts = 0;
  } else {
    lcd.setCursor(0,0);
    lcd.print("Sai Mat Khau");
    Serial.println("Wrong password -> Buzzer alarm");
    beepError();   
    attempts++;
    if (attempts >= maxAttempts) {
      locked = true;
      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("LOCKED!");
      lcd.setCursor(0,1);
      lcd.print("Quet the tu");
    }
  }
  delay(2000);
  if (!locked) resetInput();
  input = "";
}

// ==== Xử lý phím từ keypad ====
void handleKey(char key) {
  if (locked) return;

  if (key == 'A') { // Xác nhận
    if (mode == NORMAL) {
      checkPassword();
    } else if (mode == CHANGE_OLD) {
      if (input == password) {
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("Nhap MK moi:");
        input = "";
        mode = CHANGE_NEW;
      } else {
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("Sai MK cu!");
        delay(2000);
        mode = NORMAL;
        resetInput();
      }
    } else if (mode == CHANGE_NEW) {
      if (isValidPassword(input)) {
        password = input;
        savePassword(password);    
        Serial.print("Da luu password moi: ");
        Serial.println(password);
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("MK da doi!");
        delay(2000);
        mode = NORMAL;
        resetInput();
      } else {
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("MK khong hop le!");
        delay(2000);
        mode = NORMAL;
        resetInput();
      }
    }
  }
  else if (key == 'B') { // Xóa ký tự
    if (input.length() > 0) {
      input.remove(input.length()-1);
      lcd.setCursor(input.length(),1);
      lcd.print(" ");
      lcd.setCursor(input.length(),1);
    }
  }
  else if (key == 'C') { // Đổi mật khẩu
    mode = CHANGE_OLD;
    input = "";
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("Nhap MK cu:");
  }
  else if (key == 'D') { // Reset mật khẩu
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("Reset MK?");
    lcd.setCursor(0,1);
    lcd.print("#=Yes  *=No");

    while (true) {
      char confirmKey = keypad.getKey();
      if (confirmKey) {
        if (confirmKey == '#') { 
          lcd.clear();
          lcd.setCursor(0,0);
          lcd.print("Nhap PIN:");
          String enteredPin = "";

          while (true) {
            char pinKey = keypad.getKey();
            if (pinKey) {
              if (pinKey >= '0' && pinKey <= '9') {
                enteredPin += pinKey;
                lcd.setCursor(enteredPin.length()-1,1);
                lcd.print("*");
              } else if (pinKey == 'A') {
                if (enteredPin == pinReset) {
                  resetPassword();          
                  password = loadPassword(); 
                  Serial.println("Reset thanh cong, password = 1234");
                  lcd.clear();
                  lcd.setCursor(0,0);
                  lcd.print("Reset thanh cong!");
                } else {
                  lcd.clear();
                  lcd.setCursor(0,0);
                  lcd.print("PIN sai!");
                }
                delay(2000);
                resetInput();
                break;
              } else if (pinKey == 'B') {
                if (enteredPin.length() > 0) {
                  enteredPin.remove(enteredPin.length()-1);
                  lcd.setCursor(enteredPin.length(),1);
                  lcd.print(" ");
                  lcd.setCursor(enteredPin.length(),1);
                }
              }
            }
          }
          break;
        } else if (confirmKey == '*') { 
          lcd.clear();
          resetInput();
          break;
        }
      }
    }
  }
  else { // nhập ký tự thường
    if (input.length() < 16) {
      input += key;
      lcd.setCursor(input.length()-1,1);
      lcd.print("*");
    }
  }
}

void autoCloseIfNoPerson() {
  if (waitForPerson && !personDetected) {
    unsigned long elapsed = millis() - openTime;
    int remaining = countdownTime - (elapsed / 1000);

    if (remaining >= 0) {
      // Hiển thị đếm ngược
      lcd.setCursor(0,0);
      lcd.print("Khong co nguoi ");
      lcd.setCursor(0,1);
      lcd.print("Dong sau: ");
      lcd.print(remaining);
      lcd.print("s  ");
    }

    if (elapsed >= autoCloseTime) {
      Serial.println("Khong co nguoi -> Tu dong dong cua sau 10s");
      lockServo.write(80); // đóng cửa
      waitForPerson = false;
      personDetected = false;
      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("Cua dong lai");
      delay(1500);
      resetInput();
    }
  }
}

void beepError() {
  for (int i = 0; i < 3; i++) {   
    tone(BUZZER_PIN, 2000);   
    delay(500);    
    noTone(BUZZER_PIN);      
    delay(500);
  }
}
