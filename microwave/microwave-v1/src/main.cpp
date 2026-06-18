#include <Arduino.h>
#include <Bounce2.h>
#include <TM1637Display.h>

// --- Конфігурація Пінів ---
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
#define PIN_BTN_CLOCK A0
#define PIN_DISPLAY_CLK 5
#define PIN_DISPLAY_DIO 6

// --- Ініціалізація периферії ---
TM1637Display display(PIN_DISPLAY_CLK, PIN_DISPLAY_DIO);

Bounce2::Button btnStart = Bounce2::Button();
Bounce2::Button btnStop = Bounce2::Button();
Bounce2::Button btnEncSw = Bounce2::Button();
Bounce2::Button doorSwitch = Bounce2::Button();
Bounce2::Button btnClock = Bounce2::Button();

// --- Стейт-машина (Стани системи) ---
enum State
{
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

// --- Константи конфігурації ---
const unsigned long MAX_COOKING_SECONDS = 30 * 60;
const unsigned long LIGHT_TIMEOUT = 30000; // 30 сек світла при відкритих дверях
const unsigned long MAGNETRON_CYCLE = 30000;
const unsigned long FINISH_ANIM_SPEED = 350;
const unsigned long FAN_COOLING_TIMEOUT =
    15000; // 15 сек обдування після роботи
const unsigned long IDLE_TIMEOUT = 20000;

// --- Змінні таймерів та системного часу ---
unsigned long currentMillis = 0;
unsigned long previousMillis = 0;
unsigned long doorOpenMillis = 0;
unsigned long powerCycleMillis = 0;
unsigned long finishAnimMillis = 0;
unsigned long fanCoolingMillis = 0;
unsigned long childLockVisibleMillis = 0;
unsigned long clockTickMillis = 0;
unsigned long userActivityMillis = 0;
unsigned long powTextMillis = 0;
unsigned long stopHoldMillis = 0;

// --- Змінні годинника RTC ---
int clockHours = 12;
int clockMinutes = 0;
int clockSeconds = 0;
int tempClockHours = 12;
int tempClockMinutes = 0;

// --- Прапорці та змінні стану ---
unsigned long cookingSeconds = 0;
int currentPower = 100;
bool lastDoorState = HIGH;
bool doorClosed = false;
bool childLock = false;
bool showPowText = false;

// --- Енкодер ---
volatile int encoderPos = 0;
volatile int lastClkState;

// --- Кастомні символи екрану ---
const uint8_t childData[] = {
    SEG_F | SEG_E | SEG_D, SEG_A | SEG_B | SEG_C | SEG_D | SEG_F | SEG_E,
    SEG_A | SEG_D | SEG_F | SEG_E,
    SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G}; // "LOC8"

const uint8_t animFrames[6][4] = {
    {0x01, 0x00, 0x00, 0x00}, {0x00, 0x01, 0x00, 0x00}, {0x00, 0x00, 0x01, 0x00}, {0x00, 0x00, 0x00, 0x01}, {0x00, 0x00, 0x00, 0x08}, {0x00, 0x00, 0x08, 0x00}};
int animStage = 0;

// -------------------------------------------------
// Прототипи функцій
// -------------------------------------------------
void updateHardware();
void updateClock();
void handleChildLockLogic();
// bool checkChildLockDisplay();
void triggerChildLockDisplay();
void handleDoorStateDetection();
void stopHeating();
void displayTime(int minutes, int seconds, bool showColon = true);
void updateEncoder();

void handleStateFirstStart();
void handleStateIdle();
void handleStateClockSetHH();
void handleStateClockSetMM();
void handleStatePowerSet();
void handleStateCooking();
void handleStatePaused();
void handleStateFinished();

void manageMagnetronPower();
void handleCookingEncoder();

// -------------------------------------------------
// Setup / Loop
// -------------------------------------------------
void setup()
{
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

void loop()
{
    currentMillis = millis();
    updateHardware();
    updateClock();
    handleDoorStateDetection(); // Тільки фіксує час відкриття дверей

    // ВИПРАВЛЕННЯ 1: Якщо замок активний, примусово очищуємо позицію енкодера
    // if (checkChildLockDisplay())
    // {
    //     encoderPos = 0;
    //     return;
    // }

    // Головний автомат станів
    switch (currentState)
    {
    case FIRST_START:
        handleStateFirstStart();
        break;
    case IDLE:
        handleStateIdle();
        break;
    case CLOCK_SET_HH:
        handleStateClockSetHH();
        break;
    case CLOCK_SET_MM:
        handleStateClockSetMM();
        break;
    case POWER_SET:
        handleStatePowerSet();
        break;
    case COOKING:
        handleStateCooking();
        break;
    case PAUSED:
        handleStatePaused();
        break;
    case FINISHED:
        handleStateFinished();
        break;
    }
}

// -------------------------------------------------
// Логіка оновлення периферії
// -------------------------------------------------
void updateHardware()
{
    btnStart.update();
    btnStop.update();
    btnEncSw.update();
    doorSwitch.update();
    btnClock.update();
    doorClosed = doorSwitch.isPressed();
}

void updateClock()
{
    if (currentMillis - clockTickMillis >= 1000)
    {
        clockTickMillis = currentMillis;
        clockSeconds++;
        if (clockSeconds >= 60)
        {
            clockSeconds = 0;
            clockMinutes++;
        }
        if (clockMinutes >= 60)
        {
            clockMinutes = 0;
            clockHours++;
        }
        if (clockHours >= 24)
        {
            clockHours = 0;
        }
    }
}

void handleChildLockLogic()
{
    if (btnStop.isPressed())
    {
        if (stopHoldMillis == 0)
            stopHoldMillis = currentMillis;
        if (currentMillis - stopHoldMillis >= 3000)
        {
            childLock = !childLock;
            tone(PIN_BUZZER, 1000, 400);
            childLockVisibleMillis = currentMillis + 2000;
            display.clear();
            stopHoldMillis = currentMillis;
        }
    }
    else
    {
        stopHoldMillis = 0;
    }
}

void triggerChildLockDisplay()
{
    if (childLock)
    {
        childLockVisibleMillis = currentMillis + 2000;
        encoderPos = 0; // Обов'язково скидаємо крок енкодера, щоб він не зберігся
        if (currentMillis < childLockVisibleMillis)
        {
            display.setSegments(childData);
            return;
        }
        return;
    }
}

// bool checkChildLockDisplay()
// {
//     if (childLock)
//     {
//         // Якщо натиснуто будь-що під час блокування, продовжуємо показ тексту
//         // LOC8
//         if (btnStart.pressed() || btnStop.pressed() || btnEncSw.pressed() ||
//             encoderPos != 0 || btnClock.pressed())
//         {
//             childLockVisibleMillis = currentMillis + 2000;
//         }

//     }
//     return false;
// }

// Функція ТІЛЬКИ фіксує момент зміни стану дверей
void handleDoorStateDetection()
{
    if (!doorClosed)
    {
        if (lastDoorState == HIGH)
        {
            doorOpenMillis = currentMillis;
            lastDoorState = LOW;
        }
    }
    else
    {
        lastDoorState = HIGH;
    }
}

void stopHeating()
{
    digitalWrite(PIN_RELAY_MAG, LOW);
    fanCoolingMillis = currentMillis;
    currentState = PAUSED;
}

void displayTime(int minutes, int seconds, bool showColon)
{
    int timeToDisplay = (minutes * 100) + seconds;
    display.showNumberDecEx(timeToDisplay, showColon ? 0b01000000 : 0, true, 4,
                            0);
}

void updateEncoder()
{
    int currentClkState = digitalRead(PIN_ENC_CLK);
    if (currentClkState != lastClkState && currentClkState == LOW)
    {
        if (digitalRead(PIN_ENC_DT) != currentClkState)
        {
            encoderPos++;
        }
        else
        {
            encoderPos--;
        }
    }
    lastClkState = currentClkState;
}

// -------------------------------------------------
// РЕЖИМИ РОБОТИ (Тут зосереджено керування реле)
// -------------------------------------------------

void handleStateFirstStart()
{
    tempClockHours = 12;
    tempClockMinutes = 0;
    currentState = CLOCK_SET_HH;
}

void handleStateIdle()
{
    displayTime(clockHours, clockMinutes, (currentMillis / 500) % 2 == 0);
    // handleChildLockLogic();
    if (btnClock.pressed() || btnEncSw.pressed() || btnStart.pressed() || btnStop.pressed() && childLock)
    {
        triggerChildLockDisplay();
        return;
    }

    // КЕРУВАННЯ РЕЛЕ В IDLE:
    if (!doorClosed)
    {
        // Двері відчинені — вентилятор вимкнено, світло горить перші 30 секунд
        digitalWrite(PIN_RELAY_FAN, LOW);
        fanCoolingMillis = 0;
        if (currentMillis - doorOpenMillis < LIGHT_TIMEOUT)
        {
            digitalWrite(PIN_RELAY_LAMP, HIGH);
        }
        else
        {
            digitalWrite(PIN_RELAY_LAMP, LOW);
        }
    }
    else
    {
        // Двері зачинені — світло вимкнено, але перевіряємо пост-охолодження
        // вентилятора
        digitalWrite(PIN_RELAY_LAMP, LOW);

        if (fanCoolingMillis > 0 &&
            (currentMillis - fanCoolingMillis < FAN_COOLING_TIMEOUT))
        {
            digitalWrite(PIN_RELAY_FAN, HIGH);
        }
        else
        {
            digitalWrite(PIN_RELAY_FAN, LOW);
            fanCoolingMillis = 0;
        }
    }

    // Опитування кнопок та енкодера для переходу в інші стани
    if (btnClock.pressed())
    {
        tone(PIN_BUZZER, 1500, 50);
        tempClockHours = clockHours;
        tempClockMinutes = clockMinutes;
        currentState = CLOCK_SET_HH;
    }

    if (encoderPos != 0)

    {
        cookingSeconds = encoderPos * 10;
        if ((int)cookingSeconds < 0)
            cookingSeconds = 0;
        encoderPos = 0;
        tone(PIN_BUZZER, 1500, 30);
        userActivityMillis = currentMillis;
        showPowText = false;
        currentState = POWER_SET;
    }

    if (btnStart.pressed() && doorClosed)
    {
        tone(PIN_BUZZER, 2000, 100);
        cookingSeconds += 30;
        userActivityMillis = currentMillis;
        powerCycleMillis = currentMillis;
        previousMillis = currentMillis;
        currentState = COOKING;
    }
}

void handleStatePowerSet()
{
    if (currentMillis - userActivityMillis >= IDLE_TIMEOUT)
    {
        cookingSeconds = 0;
        currentState = IDLE;
        return;
    }

    // КЕРУВАННЯ РЕЛЕ В POWER_SET (аналогічно до IDLE)
    if (!doorClosed)
    {
        digitalWrite(PIN_RELAY_FAN, LOW);
        if (currentMillis - doorOpenMillis < LIGHT_TIMEOUT)
            digitalWrite(PIN_RELAY_LAMP, HIGH);
        else
            digitalWrite(PIN_RELAY_LAMP, LOW);
    }
    else
    {
        digitalWrite(PIN_RELAY_LAMP, LOW);
        digitalWrite(PIN_RELAY_FAN, LOW);
    }

    if (btnEncSw.pressed())
    {
        if (showPowText)
        {
            currentPower -= 20;
            if (currentPower < 20)
                currentPower = 100;
        }
        showPowText = true;
        tone(PIN_BUZZER, 1600, 80);
        userActivityMillis = currentMillis;
        powTextMillis = currentMillis;
    }

    if (encoderPos != 0)
    {
        int change = encoderPos * 10;
        if ((int)cookingSeconds + change >= 0)
            cookingSeconds += change;
        if (cookingSeconds > MAX_COOKING_SECONDS)
            cookingSeconds = MAX_COOKING_SECONDS;
        encoderPos = 0;
        tone(PIN_BUZZER, 1500, 30);
        userActivityMillis = currentMillis;
        showPowText = false;
    }

    if (btnStart.pressed() && doorClosed && cookingSeconds > 0)
    {
        tone(PIN_BUZZER, 2000, 50);
        userActivityMillis = currentMillis;
        powerCycleMillis = currentMillis;
        previousMillis = currentMillis;
        currentState = COOKING;
        return;
    }

    if (showPowText)
    {
        if (currentMillis - powTextMillis < 5000)
            display.showNumberDec(currentPower, false, 4, 0);
        else
            showPowText = false;
    }
    else
    {
        displayTime(cookingSeconds / 60, cookingSeconds % 60);
    }

    if (btnStop.pressed())
    {
        tone(PIN_BUZZER, 1000, 150);
        cookingSeconds = 0;
        currentState = IDLE;
    }
}

void handleStateCooking()
{
    displayTime(cookingSeconds / 60, cookingSeconds % 60);

    // КЕРУВАННЯ РЕЛЕ В COOKING:
    if (!doorClosed)
    {
        stopHeating(); // Якщо двері відчинили — скидаємо в PAUSED
        return;
    }

    // Двері зачинені, йде готування — ВСЕ ввімкнено
    digitalWrite(PIN_RELAY_LAMP, HIGH);
    digitalWrite(PIN_RELAY_FAN, HIGH);
    manageMagnetronPower();

    if (btnStart.pressed())
    {
        cookingSeconds += 30;
        if (cookingSeconds > MAX_COOKING_SECONDS)
            cookingSeconds = MAX_COOKING_SECONDS;
        tone(PIN_BUZZER, 2000, 50);
    }

    handleCookingEncoder();

    if (currentMillis - previousMillis >= 1000)
    {
        previousMillis = currentMillis;
        if (cookingSeconds > 0)
        {
            cookingSeconds--;
        }
        else
        {
            digitalWrite(PIN_RELAY_MAG, LOW);
            fanCoolingMillis = currentMillis;
            finishAnimMillis = currentMillis;
            animStage = 0;
            currentState = FINISHED;
            return;
        }
    }

    if (btnStop.pressed())
    {
        tone(PIN_BUZZER, 1000, 150);
        stopHeating();
    }
}

void handleStatePaused()
{
    // Блимання часу
    if ((currentMillis / 500) % 2 == 0)
        displayTime(cookingSeconds / 60, cookingSeconds % 60);
    else
        display.clear();

    // КЕРУВАННЯ РЕЛЕ В PAUSED:
    if (!doorClosed)
    {
        digitalWrite(PIN_RELAY_MAG, LOW);
        digitalWrite(PIN_RELAY_FAN, LOW);
        fanCoolingMillis = 0;
        if (currentMillis - doorOpenMillis < LIGHT_TIMEOUT)
            digitalWrite(PIN_RELAY_LAMP, HIGH);
        else
            digitalWrite(PIN_RELAY_LAMP, LOW);
    }
    else
    {
        // На паузі двері зачинені — світло горить ТІЛЬКИ поки працює
        // пост-охолодження вентилятора
        if (fanCoolingMillis > 0 &&
            (currentMillis - fanCoolingMillis < FAN_COOLING_TIMEOUT))
        {
            digitalWrite(PIN_RELAY_FAN, HIGH);
            digitalWrite(PIN_RELAY_LAMP, HIGH);
        }
        else
        {
            digitalWrite(PIN_RELAY_FAN, LOW);
            digitalWrite(PIN_RELAY_LAMP, LOW);
            fanCoolingMillis = 0;
        }
    }

    if (btnStart.pressed() && doorClosed)
    {
        tone(PIN_BUZZER, 2000, 100);
        powerCycleMillis = currentMillis;
        previousMillis = currentMillis;
        fanCoolingMillis = 0;
        currentState = COOKING;
    }

    if (btnStop.pressed())
    {
        tone(PIN_BUZZER, 1000, 150);
        cookingSeconds = 0;
        fanCoolingMillis = 0;
        digitalWrite(PIN_RELAY_FAN, LOW);
        digitalWrite(PIN_RELAY_LAMP, LOW);
        currentState = IDLE;
    }
}

void handleStateFinished()
{
    digitalWrite(PIN_RELAY_MAG, LOW);
    digitalWrite(PIN_RELAY_LAMP, LOW);
    // digitalWrite(PIN_RELAY_FAN, LOW);

    if (currentMillis - finishAnimMillis >= FINISH_ANIM_SPEED)
    {
        finishAnimMillis = currentMillis;
        display.setSegments(animFrames[animStage]);

        if (animStage == 0 || animStage == 2 || animStage == 4)
        {
            tone(PIN_BUZZER, 1800, 100);
        }

        animStage++;
        if (animStage >= 6)
        {
            cookingSeconds = 0;
            currentState = IDLE;
        }
    }
}

void handleStateClockSetHH()
{
    if ((currentMillis / 300) % 2 == 0)
        displayTime(tempClockHours, tempClockMinutes);
    else
        display.clear();

    if (encoderPos != 0)
    {
        tempClockHours += encoderPos;
        if (tempClockHours > 23)
            tempClockHours = 0;
        if (tempClockHours < 0)
            tempClockHours = 23;
        encoderPos = 0;
    }

    if (btnEncSw.pressed() || btnClock.pressed())
    {
        tone(PIN_BUZZER, 1500, 50);
        currentState = CLOCK_SET_MM;
    }
}

void handleStateClockSetMM()
{
    if ((currentMillis / 300) % 2 == 0)
        displayTime(tempClockHours, tempClockMinutes);
    else
        display.clear();

    if (encoderPos != 0)
    {
        tempClockMinutes += encoderPos;
        if (tempClockMinutes > 59)
            tempClockMinutes = 0;
        if (tempClockMinutes < 0)
            tempClockMinutes = 59;
        encoderPos = 0;
    }

    if (btnEncSw.pressed() || btnClock.pressed())
    {
        tone(PIN_BUZZER, 2000, 100);
        clockHours = tempClockHours;
        clockMinutes = tempClockMinutes;
        clockSeconds = 0;
        currentState = IDLE;
    }
}

// -------------------------------------------------
// Помічники
// -------------------------------------------------
void manageMagnetronPower()
{
    unsigned long activeDutyThreshold =
        (MAGNETRON_CYCLE * (unsigned long)currentPower) / 100;
    if ((currentMillis - powerCycleMillis) < activeDutyThreshold)
    {
        digitalWrite(PIN_RELAY_MAG, HIGH);
    }
    else if ((currentMillis - powerCycleMillis) < MAGNETRON_CYCLE)
    {
        digitalWrite(PIN_RELAY_MAG, LOW);
    }
    else
    {
        powerCycleMillis = currentMillis;
    }
}

void handleCookingEncoder()
{
    if (encoderPos != 0)
    {
        int change = encoderPos * 10;
        if ((int)cookingSeconds + change >= 0)
            cookingSeconds += change;
        if (cookingSeconds > MAX_COOKING_SECONDS)
            cookingSeconds = MAX_COOKING_SECONDS;
        encoderPos = 0;
        tone(PIN_BUZZER, 1500, 30);
    }
}