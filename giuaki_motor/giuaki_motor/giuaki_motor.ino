#include <Keypad.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>
#include "Store_flash.h"


#define I2C_SDA 4
#define I2C_SCL 5
LiquidCrystal_I2C lcd(0x27, 16, 2); 

#define button 1

const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};


byte rowPins[ROWS] = {2, 3, 8, 0};       // R0-R3
byte colPins[COLS] = {6, 7, 18, 19};     // C0-C3

Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);


Servo lockServo;
const int SERVO_PIN = 10;  // PWM


String password;  
String input = "";

int attempts = 0;
const int maxAttempts = 10;
bool locked = false;

enum Mode { NORMAL, CHANGE_OLD, CHANGE_NEW };
Mode mode = NORMAL;

const String pinReset = "0000"; // mã PIN reset


void setup() {
  Serial.begin(115200);

  // Init EEPROM
  initStorage();
  password = loadPassword(); 
  Serial.print("Password dang luu trong flash: ");
  Serial.println(password);

  // LCD init
  Wire.begin(I2C_SDA, I2C_SCL);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0,0);
  lcd.print("Nhap mat khau:");

  // Servo init
  lockServo.attach(SERVO_PIN);
  lockServo.write(90); 
  pinMode(button,INPUT_PULLUP);
}



void loop() {
  char key = keypad.getKey();
  if (key) {
    handleKey(key);
  }
}

void resetInput() {
  input = "";
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Nhap mat khau:");
}

void openLock() {
  lockServo.write(180); // mở cửa
  delay(3000);
  lockServo.write(90 );  // khóa lại
}

void checkPassword() {
  lcd.clear();
  if (input == password) {
    lcd.setCursor(0,0);
    lcd.print("Mat Khau Dung");
    Serial.println("OPEN");

    openLock();
    attempts = 0;
  } else {
    lcd.setCursor(0,0);
    lcd.print("Sai Mat Khau");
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
  else if (key == 'C') { 
    mode = CHANGE_OLD;
    input = "";
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("Nhap MK cu:");
  }
  else if (key == 'D') { 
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
        } else if (confirmKey == '*') { // hủy reset
          lcd.clear();
          resetInput();
          break;
        }
      }
    }
  }
  else { 
    if (input.length() < 16) {
      input += key;
      lcd.setCursor(input.length()-1,1);
      lcd.print("*");
    }
  }
}
