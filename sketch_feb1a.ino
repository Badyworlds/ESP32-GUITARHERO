#include <Arduino.h>
#include <Bounce2.h>    
#include <BleGamepad.h>

// Конфигурация
#define TOTAL_BUTTONS 20
#define LED_PIN 4        // Первый светодиод
#define LED_PIN_2 5    // Второй светодиод
const int whammyPin = 15;
int previousWhammyVal = 0;
const int analogThreshold = 25;

// Пин для измерения напряжения АКБ (аналоговый вход)
#define BATTERY_SENSE_PIN 2  // Аналоговый пин (обычно GPIO36)
const float MAX_BATTERY_VOLT = 4.2;  // Макс. напряжение Li‑ion АКБ (4.2 В)
const float MIN_BATTERY_VOLT = 3.3;  // Мин. напряжение (критический уровень)

// Параметры делителя напряжения
const float DIVIDER_R1 = 220000.0;  // 220 кОм
const float DIVIDER_R2 = 220000.0;  // 220 кОм
const float DIVIDER_COEFF = (DIVIDER_R1 + DIVIDER_R2) / DIVIDER_R2;  // = 2

// Пины кнопок
#define TEST4 99
#define TEST5 98
#define TEST6 97
#define TEST1 96
#define TEST2 95
#define TEST3 34
#define GREEN     23
#define RED       22
#define YELLOW    21
#define BLUE      19
#define ORANGE    27
#define START     13    
#define DOWN      14    // Отдельная кнопка DOWN STRUM
#define UP        18    // Отдельная кнопка UP STRUM
#define SELECT    12
#define PS_BUTTON 26
#define UP_DPAD   25    // D-pad: вверх
#define DOWN_DPAD 36    // D-pad: вниз
#define LEFT_DPAD  32  // D-pad: влево
#define RIGHT_DPAD 33  // D-pad: вправо

// Логические номера кнопок для BLE (соответствие стандарту Xbox)
const int inputPins[TOTAL_BUTTONS] = {
    TEST4, TEST5, TEST6, TEST1, TEST2, TEST3,  // 0–5: тестовые пины
    GREEN, RED, YELLOW, BLUE, ORANGE,            // 6–10: цветные кнопки
    UP, DOWN,                                    // 11–12: отдельные кнопки UP/DOWN
    UP_DPAD, DOWN_DPAD, LEFT_DPAD, RIGHT_DPAD, // 13–16: D-pad как кнопки
    START, SELECT, PS_BUTTON                     // 17–19: системные кнопки
};

// Маппинг физических кнопок (номера для BLE)
const byte physicalButtons[TOTAL_BUTTONS] = {
    0, 0, 0, 0, 0, 0,  // 0–5: тестовые кнопки (не задействованы)
    1, 2, 3, 4, 5,             // 6–10: цветные кнопки
    8, 7,                     // 11–12: UP=7, DOWN=8
    13, 14, 15, 16,          // 13–16: D-pad
    10, 9, 17                 // 17–19: START=10, SELECT=9, PS=17
};

// Объекты
BleGamepad bleGamepad("Guitar Hero®", "Custom", 100); // Вписываете сюда ваше название, производителя
Bounce debouncers[TOTAL_BUTTONS];

// Переменные для отслеживания АКБ
unsigned long lastBatteryCheck = 0;
const unsigned long BATTERY_CHECK_INTERVAL = 5000;  // Проверка каждые 5 сек


void setup() {
    Serial.begin(115200);
    Serial.println("Starting BLE Gamepad...");


    // Инициализация светодиодов
    pinMode(LED_PIN, OUTPUT);
    pinMode(LED_PIN_2, OUTPUT);

    // Моргаем светодиодами при старте (5 раз)
    for (int i = 0; i < 5; i++) {
        digitalWrite(LED_PIN, LOW);
        digitalWrite(LED_PIN_2, LOW);
        delay(100);
        digitalWrite(LED_PIN, HIGH);
        digitalWrite(LED_PIN_2, HIGH);
        delay(100);
    }

    // Настройка пинов и дебаунсеров
    for (byte i = 0; i < TOTAL_BUTTONS; i++) {  
        debouncers[i].attach(inputPins[i], INPUT_PULLUP);  
        debouncers[i].interval(10);   
    }  

    // Конфигурация BLE Gamepad
    BleGamepadConfiguration bleGamepadConfig;    
    bleGamepadConfig.setButtonCount(24); // Поддерживаем номера до 23
    bleGamepadConfig.setAutoReport(false);
    bleGamepad.begin(&bleGamepadConfig);
}

void loop() {
    if (bleGamepad.isConnected()) {
        // Режим подключённого устройства
        digitalWrite(LED_PIN, HIGH);
        digitalWrite(LED_PIN_2, LOW);

        bool sendReport = false;

        // Обработка всех кнопок (0–19)
        for (byte i = 0; i < TOTAL_BUTTONS; i++) {
            debouncers[i].update();

            if (debouncers[i].fell()) {
                bleGamepad.press(physicalButtons[i]);
                sendReport = true;
                Serial.printf("Button %d pressed (pin %d)\n", physicalButtons[i], inputPins[i]);
            }
            else if (debouncers[i].rose()) {
                bleGamepad.release(physicalButtons[i]);
                sendReport = true;
                Serial.printf("Button %d released (pin %d)\n", physicalButtons[i], inputPins[i]);
            }
        }

        // Обработка Whammy
        int currentWhammyVal = analogRead(whammyPin);
        if (abs(currentWhammyVal - previousWhammyVal) > analogThreshold) {
            int mappedValue = map(currentWhammyVal, 0, 4095, 0, 32767);
            bleGamepad.setRY(mappedValue);
            previousWhammyVal = currentWhammyVal;
            sendReport = true;
        }

        // Проверка заряда АКБ (раз в 5 секунд)
        if (millis() - lastBatteryCheck >= BATTERY_CHECK_INTERVAL) {
            lastBatteryCheck = millis();
            
            int sensorValue = analogRead(BATTERY_SENSE_PIN);
            float voltage = sensorValue * (3.3 / 4095.0);  // Для 12‑бит АЦП (ESP32), опорное 3.3 В
            voltage *= DIVIDER_COEFF;  // Учёт делителя напряжения

            // Расчёт уровня заряда в %
            int batteryLevel = 0;
            if (voltage >= MAX_BATTERY_VOLT) {
                batteryLevel = 100;
            } else if (voltage <= MIN_BATTERY_VOLT) {
                batteryLevel = 0;
            } else {
                batteryLevel = (int)(((voltage - MIN_BATTERY_VOLT) /
                                  (MAX_BATTERY_VOLT - MIN_BATTERY_VOLT)) * 100);
            }

            // Передача уровня заряда через BLE
            bleGamepad.setBatteryLevel(batteryLevel);
            Serial.printf("Battery: %d%% (%0.2f V)\n", batteryLevel, voltage);
            sendReport = true;
        }

        if (sendReport) {
            bleGamepad.sendReport();
        }
    } else {
        // Режим ожидания подключения
        digitalWrite(LED_PIN, LOW);
        digitalWrite(LED_PIN_2, LOW);
        delay(100);
        digitalWrite(LED_PIN, HIGH);
        digitalWrite(LED_PIN_2, HIGH);
        delay(900);
    }
}