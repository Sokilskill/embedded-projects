// --- Конфігурація пінів (Arduino Nano) ---
const byte PIN_LED_TIMER = A4;
const byte PIN_LED_LOW   = A0; 
const byte PIN_LED_MID   = A1; 
const byte PIN_LED_HIGH  = A2; 
const byte PIN_LED_LIGHT = A3; 

const byte PIN_BTN_LOW = 2;
const byte PIN_BTN_MID = 3;
const byte PIN_BTN_HIGH = 4;
const byte PIN_BTN_LIGHT = 5;
const byte PIN_BTN_TIMER = 6;

const byte PIN_RELAY_LOW = 7;
const byte PIN_RELAY_MID = 8;
const byte PIN_RELAY_HIGH = 9;
const byte PIN_RELAY_LIGHT = 10;
const byte PIN_BUZZER = 11;

// --- Логіка реле (Змініть LOW на HIGH, якщо у вас реле високого рівня) ---
const byte RELAY_ON = HIGH;
const byte RELAY_OFF = LOW;


// --- Стани пристрою ---
enum SpeedState { SPEED_OFF, SPEED_LOW, SPEED_MID, SPEED_HIGH };
SpeedState currentSpeed = SPEED_OFF;
SpeedState targetSpeed = SPEED_OFF;

bool lightState = false;
bool timerActive = false;
bool timerLedState = false;

// --- Таймінги та мілісекунди ---
unsigned long lastDebounceTime[5] = {0, 0, 0, 0, 0};
const unsigned long DEBOUNCE_DELAY = 50; // 50 мс проти брязкоту кнопки

bool lastButtonState[5] = {HIGH, HIGH, HIGH, HIGH, HIGH};
bool buttonState[5] = {HIGH, HIGH, HIGH, HIGH, HIGH};
const byte buttonPins[5] = {PIN_BTN_LOW, PIN_BTN_MID, PIN_BTN_HIGH, PIN_BTN_LIGHT, PIN_BTN_TIMER};

unsigned long deadtimeStartMs = 0;
bool inDeadtime = false;
const unsigned long DEADTIME_DELAY = 150; // 150 мс безпечна пауза для реле

unsigned long timerStartMs = 0;
unsigned long ledBlinkMs = 0;

// --- Звук (Асинхронний писк без delay) ---
unsigned long buzzerStartMs = 0;
byte buzzerStep = 0;

void startBeep() {
  buzzerStep = 1;
  buzzerStartMs = millis();
  tone(PIN_BUZZER, 3000);
}

void updateBuzzer() {
  if (buzzerStep == 0) return;
  
  unsigned long elapsed = millis() - buzzerStartMs;
  if (buzzerStep == 1 && elapsed >= 50) {
    noTone(PIN_BUZZER);
    buzzerStep = 2;
  } else if (buzzerStep == 2 && elapsed >= 100) {
    tone(PIN_BUZZER, 4500);
    buzzerStep = 3;
  } else if (buzzerStep == 3 && elapsed >= 150) {
    noTone(PIN_BUZZER);
    buzzerStep = 0; // Писк завершено
  }
}

// --- Фізичне керування мотором ---
void setMotorRelays(SpeedState speed) {
  // Перед увімкненням будь-якої швидкості ОБОВ'ЯЗКОВО вимикаємо всі інші
  digitalWrite(PIN_RELAY_LOW, RELAY_OFF);
  digitalWrite(PIN_RELAY_MID, RELAY_OFF);
  digitalWrite(PIN_RELAY_HIGH, RELAY_OFF);

  digitalWrite(PIN_LED_LOW, LOW);
  digitalWrite(PIN_LED_MID, LOW);
  digitalWrite(PIN_LED_HIGH, LOW);
  
  if (speed == SPEED_LOW) {
    digitalWrite(PIN_RELAY_LOW, RELAY_ON);
    digitalWrite(PIN_LED_LOW, HIGH);
  } else if (speed == SPEED_MID) {
    digitalWrite(PIN_RELAY_MID, RELAY_ON);
    digitalWrite(PIN_LED_LOW, HIGH);
    digitalWrite(PIN_LED_MID, HIGH);
  } else if (speed == SPEED_HIGH) {
    digitalWrite(PIN_RELAY_HIGH, RELAY_ON);
    digitalWrite(PIN_LED_LOW, HIGH);
    digitalWrite(PIN_LED_MID, HIGH);
    digitalWrite(PIN_LED_HIGH, HIGH);
  }
  currentSpeed = speed;
}

void turnAllOff() {
  targetSpeed = SPEED_OFF;
  setMotorRelays(SPEED_OFF);
  lightState = false;
  timerActive = false;
  digitalWrite(PIN_RELAY_LIGHT, RELAY_OFF);
  digitalWrite(PIN_LED_LIGHT, LOW);
  digitalWrite(PIN_LED_TIMER, LOW);
}

void setup() {
  pinMode(PIN_LED_TIMER, OUTPUT);
  pinMode(PIN_LED_LOW, OUTPUT);
  pinMode(PIN_LED_MID, OUTPUT);
  pinMode(PIN_LED_HIGH, OUTPUT);
  pinMode(PIN_LED_LIGHT, OUTPUT);

  for (int i = 0; i < 5; i++) {
    pinMode(buttonPins[i], INPUT_PULLUP);
  }

  pinMode(PIN_RELAY_LOW, OUTPUT);   pinMode(PIN_RELAY_MID, OUTPUT);
  pinMode(PIN_RELAY_HIGH, OUTPUT);  pinMode(PIN_RELAY_LIGHT, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);

  // Ставимо реле у вимкнений стан при старті
  turnAllOff();
  startBeep(); // Вітальний сигнал
}

void loop() {
  updateBuzzer();

  // --- Опитування кнопок із захистом від брязкоту ---
  for (int i = 0; i < 5; i++) {
    bool reading = digitalRead(buttonPins[i]);
    if (reading != lastButtonState[i]) {
      lastDebounceTime[i] = millis();
    }
    if ((millis() - lastDebounceTime[i]) > DEBOUNCE_DELAY) {
      if (reading != buttonState[i]) {
        buttonState[i] = reading;
        
        // Кнопка натиснута (LOW)
        if (buttonState[i] == LOW) {
          startBeep();
          
          if (i == 0) { // Низька
            targetSpeed = (currentSpeed == SPEED_LOW) ? SPEED_OFF : SPEED_LOW;
          } else if (i == 1) { // Середня
            targetSpeed = (currentSpeed == SPEED_MID) ? SPEED_OFF : SPEED_MID;
          } else if (i == 2) { // Висока
            targetSpeed = (currentSpeed == SPEED_HIGH) ? SPEED_OFF : SPEED_HIGH;
          } else if (i == 3) { // Світло
            lightState = !lightState;
            digitalWrite(PIN_RELAY_LIGHT, lightState ? RELAY_ON : RELAY_OFF);
            digitalWrite(PIN_LED_LIGHT, lightState ? HIGH : LOW);
          } else if (i == 4) { // Таймер
            if (lightState || currentSpeed != SPEED_OFF) {
              timerActive = !timerActive;
              timerStartMs = millis();
              ledBlinkMs = millis();
              if (!timerActive) digitalWrite(PIN_LED_TIMER, LOW);
            }
          }
          
          // Якщо змінилася швидкість, запускаємо захисну паузу
          if (i <= 2) {
            // Спочатку фізично все вимикаємо
            digitalWrite(PIN_RELAY_LOW, RELAY_OFF);
            digitalWrite(PIN_RELAY_MID, RELAY_OFF);
            digitalWrite(PIN_RELAY_HIGH, RELAY_OFF);
            inDeadtime = true;
            deadtimeStartMs = millis();
          }
        }
      }
    }
    lastButtonState[i] = reading;
  }

  // --- Безпечне перемикання реле по закінченню паузи (Deadtime) ---
  if (inDeadtime && (millis() - deadtimeStartMs >= DEADTIME_DELAY)) {
    inDeadtime = false;
    setMotorRelays(targetSpeed);
  }

  // --- Робота таймера ---
  if (timerActive) {
    if (millis() - ledBlinkMs > 500) {
      timerLedState = !timerLedState;
      digitalWrite(PIN_LED_TIMER, timerLedState ? HIGH : LOW);
      ledBlinkMs = millis();
    }
    
    if (millis() - timerStartMs > 5000) { // 5сек - змінити в реальному проєкті на свій час наприклад 30хв
      turnAllOff();
      startBeep(); // Звук закінчення роботи таймера
    }
  }
}
