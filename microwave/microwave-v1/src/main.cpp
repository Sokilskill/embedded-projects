#include <Arduino.h>
#include <Bounce2.h>
#include <TM1637Display.h>

#define PIN_ENC_CLK 3
#define PIN_ENC_DT 4
#define PIN_ENC_SW 2
#define PIN_BTN_START 7
#define PIN_BTN_STOP 8
#define PIN_DOOR_SWITCH 9
#define PIN_RELAY_MAG 10
#define PIN_RELAY_LAMP 11
#define PIN_RELAY_FAN 13
#define PIN_BUZZER 12
#define PIN_BTN_CLOCK A0 // clock button

#define CLK 5
#define DIO 6

TM1637Display display(CLK, DIO);

Bounce2::Button btnStart = Bounce2::Button();
Bounce2::Button btnStop = Bounce2::Button();
Bounce2::Button btnEncSw = Bounce2::Button();
Bounce2::Button doorSwitch = Bounce2::Button();
Bounce2::Button btnClock = Bounce2::Button();

enum State {
    FIRST_START,
    IDLE,
    COOKING,
    PAUSED,
    POWER_SET,
    FINISHED,
    CLOCK_SET_HH,
    CLOCK_SET_MM
};
State currentState = FIRST_START;

// Змінні часу
unsigned long cookingSeconds = 0;
unsigned long previousMillis = 0;
unsigned long doorOpenMillis = 0;
unsigned long powerCycleMillis = 0;
unsigned long finishAnimMillis = 0;
unsigned long fanCoolingMillis = 0;
unsigned long childLockVisibleMillis = 0;
unsigned long clockTickMillis = 0;
unsigned long userActivityMillis = 0;
unsigned long textTextMillis = 0;

// Годинник реального часу
int clockHours = 12;
int clockMinutes = 0;
int clockSeconds = 0;
int tempClockHours = 12;
int tempClockMinutes = 0;

int currentPower = 100;
volatile int encoderPos = 0;
volatile int lastClkState;
bool lastDoorState = HIGH;
bool childLock = false;
bool showPowText = false;
unsigned long stopHoldMillis = 0;

const unsigned long MAX_COOKING_SECONDS = 30 * 60;  // 30 хвилин максимальний час готування
const unsigned long LIGHT_TIMEOUT = 30000;          // 30 секунд до вимкнення світла після відкриття дверцят (якщо не готуємо)
const unsigned long MAGNETRON_CYCLE = 30000;        // 30 секундний цикл для керування потужністю магнетрона 
const unsigned long FINISH_ANIM_SPEED = 350;        // Швидкість анімації після завершення (350 мс між кадрами)
const unsigned long FAN_COOLING_TIMEOUT = 15000;    // 15 секунд роботи вентилятора після готування або відкриття дверцят
const unsigned long IDLE_TIMEOUT = 20000;           // 20 секунд бездіяльності в режимі POWER_SET для повернення в IDLE

const uint8_t animFrames[6][4] = {
    {0x01, 0x00, 0x00, 0x00}, {0x00, 0x01, 0x00, 0x00},
    {0x00, 0x00, 0x01, 0x00}, {0x00, 0x00, 0x00, 0x01},
    {0x00, 0x00, 0x00, 0x08}, {0x00, 0x00, 0x08, 0x00}};
int animStage = 0;

void updateEncoder();   
void displayTime(int minutes, int seconds, bool showColon = true);

void setup() {
    btnStart.attach(PIN_BTN_START, INPUT_PULLUP);
    btnStart.interval(25);
    btnStart.setPressedState(LOW);
    btnStop.attach(PIN_BTN_STOP, INPUT_PULLUP);
    btnStop.interval(25);
    btnStop.setPressedState(LOW);
    btnEncSw.attach(PIN_ENC_SW, INPUT_PULLUP);
    btnEncSw.interval(25);
    btnEncSw.setPressedState(LOW);
    doorSwitch.attach(PIN_DOOR_SWITCH, INPUT_PULLUP);
    doorSwitch.interval(40);
    doorSwitch.setPressedState(LOW);
    btnClock.attach(PIN_BTN_CLOCK, INPUT_PULLUP);
    btnClock.interval(25);
    btnClock.setPressedState(LOW);

    pinMode(PIN_ENC_CLK, INPUT_PULLUP);
    pinMode(PIN_ENC_DT, INPUT_PULLUP);
    pinMode(PIN_RELAY_MAG, OUTPUT);
    pinMode(PIN_RELAY_LAMP, OUTPUT);
    pinMode(PIN_RELAY_FAN, OUTPUT);
    pinMode(PIN_BUZZER, OUTPUT);

    digitalWrite(PIN_RELAY_MAG, LOW);
    digitalWrite(PIN_RELAY_LAMP, LOW);
    digitalWrite(PIN_RELAY_FAN, LOW);
    display.setBrightness(0x0f);

    lastClkState = digitalRead(PIN_ENC_CLK);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_CLK), updateEncoder, CHANGE);
}

void loop() {
    unsigned long currentMillis = millis();

    btnStart.update();
    btnStop.update();
    btnEncSw.update();
    doorSwitch.update();
    btnClock.update();
    bool doorClosed = doorSwitch.isPressed();

    if (currentMillis - clockTickMillis >= 1000) {
        clockTickMillis = currentMillis;
        clockSeconds++;
        if (clockSeconds >= 60) {
            clockSeconds = 0;
            clockMinutes++;
        }
        if (clockMinutes >= 60) {
            clockMinutes = 0;
            clockHours++;
        }
        if (clockHours >= 24) {
            clockHours = 0;
        }
    }

    if (currentState == FIRST_START) {
        tempClockHours = 12;
        tempClockMinutes = 0;
        currentState = CLOCK_SET_HH;
    }

    if (currentState == IDLE) {
        if (digitalRead(PIN_BTN_STOP) == LOW) {
            if (stopHoldMillis == 0)
                stopHoldMillis = currentMillis;
            if (currentMillis - stopHoldMillis >= 3000) {
                childLock = true;
                stopHoldMillis = 0;
                tone(PIN_BUZZER, 1000, 400);
                childLockVisibleMillis = currentMillis + 2000;
                display.clear();
            }
        } else {
            stopHoldMillis = 0;
            childLock = false;
        }
    }

    if (childLock && currentState == IDLE) {
        if (btnStart.pressed() || btnStop.pressed() || btnEncSw.pressed() ||
            encoderPos != 0 || btnClock.pressed()) {
            childLockVisibleMillis = currentMillis + 2000;
            encoderPos = 0;
        }
        if (currentMillis < childLockVisibleMillis) {
            uint8_t childData[] = {
                SEG_F | SEG_E | SEG_D,
                SEG_A | SEG_B | SEG_C | SEG_D | SEG_F | SEG_E,
                SEG_A | SEG_D | SEG_F | SEG_E,
                SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G};
            display.setSegments(childData); // LOC8
            return;
        }
    }

    if (!doorClosed) {
        if (lastDoorState == HIGH) {
            doorOpenMillis = currentMillis;
            lastDoorState = LOW;
        }
        digitalWrite(PIN_RELAY_LAMP, HIGH);
        digitalWrite(PIN_RELAY_FAN, LOW);
        fanCoolingMillis = 0;
        if (currentMillis - doorOpenMillis >= LIGHT_TIMEOUT &&
            currentState != COOKING) {
            digitalWrite(PIN_RELAY_LAMP, LOW);
        }
    } else {
        if (lastDoorState == LOW) {
            if (currentState != COOKING && fanCoolingMillis == 0)
                digitalWrite(PIN_RELAY_LAMP, LOW);
            lastDoorState = HIGH;
        }
    }

    switch (currentState) {
    case IDLE:
        if (fanCoolingMillis > 0) {
            if (currentMillis - fanCoolingMillis < FAN_COOLING_TIMEOUT &&
                doorClosed) {
                digitalWrite(PIN_RELAY_FAN, HIGH);
                digitalWrite(PIN_RELAY_LAMP, HIGH);
            } else {
                digitalWrite(PIN_RELAY_FAN, LOW);
                if (!doorClosed)
                    digitalWrite(PIN_RELAY_LAMP, HIGH);
                else
                    digitalWrite(PIN_RELAY_LAMP, LOW);
                fanCoolingMillis = 0;
            }
        }

        displayTime(clockHours, clockMinutes, (currentMillis / 500) % 2 == 0);

        if (btnClock.pressed()) {
            tone(PIN_BUZZER, 1500, 50);
            tempClockHours = clockHours;
            tempClockMinutes = clockMinutes;
            currentState = CLOCK_SET_HH;
        }

        if (encoderPos != 0) {
            cookingSeconds = encoderPos * 10;
            if ((int)cookingSeconds < 0)
                cookingSeconds = 0;
            encoderPos = 0;
            tone(PIN_BUZZER, 1500, 30);
            userActivityMillis = currentMillis;
            showPowText = false;
            currentState = POWER_SET;
        }

        if (btnStart.pressed()) {
            tone(PIN_BUZZER, 2000, 100);
            cookingSeconds += 30;
            userActivityMillis = currentMillis;
            if (doorClosed) {
                powerCycleMillis = currentMillis;
                previousMillis = currentMillis;
                currentState = COOKING;
            } else {
                showPowText = false;
                currentState = POWER_SET;
            }
        }
        break;

    case CLOCK_SET_HH:
        if ((currentMillis / 300) % 2 == 0)
            displayTime(tempClockHours, tempClockMinutes);
        else
            display.clear();
        if (encoderPos != 0) {
            tempClockHours += encoderPos;
            if (tempClockHours > 23)
                tempClockHours = 0;
            if (tempClockHours < 0)
                tempClockHours = 23;
            encoderPos = 0;
        }
        if (btnEncSw.pressed() || btnClock.pressed()) {
            tone(PIN_BUZZER, 1500, 50);
            currentState = CLOCK_SET_MM;
        }
        break;

    case CLOCK_SET_MM:
        if ((currentMillis / 300) % 2 == 0)
            displayTime(tempClockHours, tempClockMinutes);
        else
            display.clear();
        if (encoderPos != 0) {
            tempClockMinutes += encoderPos;
            if (tempClockMinutes > 59)
                tempClockMinutes = 0;
            if (tempClockMinutes < 0)
                tempClockMinutes = 59;
            encoderPos = 0;
        }
        if (btnEncSw.pressed() || btnClock.pressed()) {
            tone(PIN_BUZZER, 2000, 100);
            clockHours = tempClockHours;
            clockMinutes = tempClockMinutes;
            clockSeconds = 0;
            currentState = IDLE;
        }
        break;

    case POWER_SET:
        if (currentMillis - userActivityMillis >= IDLE_TIMEOUT) {
            cookingSeconds = 0;
            currentState = IDLE;
            break;
        }

        if (btnEncSw.pressed()) {
            if (showPowText) {
                currentPower -= 20;
                if (currentPower < 20)
                    currentPower = 100;
            }
            showPowText = true;
            tone(PIN_BUZZER, 1600, 80);
            userActivityMillis = currentMillis;
            textTextMillis = currentMillis;
        }

        if (encoderPos != 0) {
            int change = encoderPos * 10;
            if ((int)cookingSeconds + change >= 0)
                cookingSeconds += change;
            if (cookingSeconds > MAX_COOKING_SECONDS) {
                cookingSeconds = MAX_COOKING_SECONDS;
            }
            encoderPos = 0;
            tone(PIN_BUZZER, 1500, 30);
            userActivityMillis = currentMillis;
            showPowText = false;
        }

        if (btnStart.pressed() && doorClosed && cookingSeconds > 0 &&
            currentState != COOKING) {
            tone(PIN_BUZZER, 2000, 50);
            userActivityMillis = currentMillis;
            powerCycleMillis = currentMillis;
            previousMillis = currentMillis;
            currentState = COOKING;
        }

        if (showPowText) {
            if (currentMillis - textTextMillis < 5000) {
                display.showNumberDec(
                    currentPower,   // number: число для відображення
                    false,          // leadingZero: чи показувати нулі попереду
                4,                  // length: кількість цифр (1–4)
                    0               // pos: позиція початку (0–3)
                );
            } else {
                showPowText = false;
            }
        } else {
            displayTime(cookingSeconds / 60, cookingSeconds % 60);
        }

        if (btnStop.pressed()) {
            tone(PIN_BUZZER, 1000, 150);
            cookingSeconds = 0;
            currentState = IDLE;
        }
        break;

    case COOKING:
        displayTime(cookingSeconds / 60, cookingSeconds % 60);
        if (!doorClosed) {
            stopHeating();
            break;
        }

        if (btnStart.pressed()) {
            cookingSeconds += 30;
            tone(PIN_BUZZER, 2000, 50);
        }

        if (encoderPos != 0) {
            int change = encoderPos * 10;

            if ((int)cookingSeconds + change >= 0)
                cookingSeconds += change;

            if (cookingSeconds > MAX_COOKING_SECONDS)
                cookingSeconds = MAX_COOKING_SECONDS;

            encoderPos = 0;
            tone(PIN_BUZZER, 1500, 30);
        }

        digitalWrite(PIN_RELAY_LAMP, HIGH);
        digitalWrite(PIN_RELAY_FAN, HIGH);
        // ---- КЕРУВАННЯ ПОТУЖНІСТЮ МАГНЕТРОНА ----
        if ((currentMillis - powerCycleMillis) <
            (MAGNETRON_CYCLE * currentPower / 100)) {
            digitalWrite(PIN_RELAY_MAG,HIGH);    // Магнетрон увімкнено в межах робочого циклу
        } else if ((currentMillis - powerCycleMillis) < MAGNETRON_CYCLE) {
            digitalWrite(PIN_RELAY_MAG, LOW);   // Магнетрон відпочиває залишок циклу
        } else {
            powerCycleMillis = currentMillis;   // Перезапуск 30-секундного робочого циклу 
        }

        // ---- ЗВОРՈТНИЙ ВІДЛІК ТАЙМЕРА (1 СЕКУНДА) ----
        if (currentMillis - previousMillis >= 1000) {
            previousMillis = currentMillis;
            if (cookingSeconds > 0) {
                cookingSeconds--;
                displayTime(cookingSeconds / 60, cookingSeconds % 60);
            } else {
                // Розігрів завершено успішно
                stopHeating();
                finishAnimMillis = currentMillis;
                animStage = 0;
                currentState = FINISHED;
            }
        }

        // ---- КЛІК НА СТОП ПІД ЧАС РОБОТИ (ПАУЗА) ----
        if (btnStop.pressed()) {
            tone(PIN_BUZZER, 1000, 150);
            stopHeating();
        }
        break;

    case PAUSED:
        // ---- ЛОГІКА ОБДУВАННЯ НА ПАУЗІ (15 СЕКУНД) ----
        if (fanCoolingMillis > 0 && doorClosed) {
            if (currentMillis - fanCoolingMillis < FAN_COOLING_TIMEOUT) {
                digitalWrite(PIN_RELAY_FAN, HIGH);
                digitalWrite(PIN_RELAY_LAMP, HIGH);
            } else {
                digitalWrite(PIN_RELAY_FAN, LOW);
                digitalWrite(PIN_RELAY_LAMP, LOW);
                fanCoolingMillis = 0;
            }
        }

        // Блимання залишку часу (500 мс горить, 500 мс пустий екран)
        if ((currentMillis / 500) % 2 == 0) {
            displayTime(cookingSeconds / 60, cookingSeconds % 60);
        } else {
            display.clear();
        }

        // Зняття з паузи (Продовжити роботу)
        if (btnStart.pressed() && doorClosed) {
            tone(PIN_BUZZER, 2000, 100);
            powerCycleMillis = currentMillis;
            previousMillis = currentMillis;
            fanCoolingMillis = 0; // Скидаємо таймер пост-охолодження
            currentState = COOKING;
        }

        // Друге натискання на СТОП (Повне скасування)
        if (btnStop.pressed()) {
            tone(PIN_BUZZER, 1000, 150);
            cookingSeconds = 0;
            fanCoolingMillis = 0;
            digitalWrite(PIN_RELAY_FAN, LOW);
            digitalWrite(PIN_RELAY_LAMP, LOW);
            currentState = IDLE;
        }
        break;

    case FINISHED:
        // ---- АНІМАЦІЯ БІГУНЦІВ КІНЦЯ ПРОГРАМИ ----
        if (currentMillis - finishAnimMillis >= FINISH_ANIM_SPEED) {
            finishAnimMillis = currentMillis;
            display.setSegments(animFrames[animStage]);

            // Синхронні красиві писки бузера на 0, 2 та 4 кроках анімації
            if (animStage == 0 || animStage == 2 || animStage == 4) {
                tone(PIN_BUZZER, 1800, 100);
            }

            animStage++;

            if (animStage >= 6) {
                cookingSeconds = 0;
                currentState = IDLE; // Повернення в режим годинника
            }
        }
        break;
    }
}

// ---- ДОПОМІЖНІ ФУНКЦІЇ ПОЗА ЦИКЛОМ LOOP ----

// Виведення часу у форматі ММ:СС із керуванням двокрапкою
void displayTime(int minutes, int seconds, bool showColon) {
    int timeToDisplay = (minutes * 100) + seconds;
    display.showNumberDecEx(timeToDisplay, showColon ? 0b01000000 : 0, true, 4,
                            0);
}

// Апаратне зчитування поворотів енкодера KY-040 через переривання
void updateEncoder() {
    int currentClkState = digitalRead(PIN_ENC_CLK);
    if (currentClkState != lastClkState && currentClkState == LOW) {
        if (digitalRead(PIN_ENC_DT) != currentClkState) {
            encoderPos++; // Обертання за годинниковою стрілкою
        } else {
            encoderPos--; // Обертання проти годинникової стрілки
        }
    }
    lastClkState = currentClkState;
}

// вимкненн магнетрона 
void stopHeating() {
    digitalWrite(PIN_RELAY_MAG, LOW);
    fanCoolingMillis = millis();
    currentState = PAUSED;
}