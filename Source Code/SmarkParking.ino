#define BLYNK_TEMPLATE_ID "TMPL6__JuwO0E"
#define BLYNK_TEMPLATE_NAME "Smart Parking"
#define BLYNK_AUTH_TOKEN "P0FvlV_8jqng772MxsKvzGxIGFwZCSQb"

#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#define IR_BARRIER_OUT 15
#define IR_BARRIER_IN 4
#define SERVO_PIN 16
#define MQ2_PIN 36
#define BUZZER_PIN 17
#define RELAY_PIN 23

#define SMOKE_THRESHOLD_ON 1200
#define SMOKE_THRESHOLD_OFF 950

#define BARRIER_OPEN_DEG 90
#define BARRIER_CLOSE_DEG 180
#define BARRIER_DELAY 3000
#define BLYNK_BARRIER_DELAY 6000

#define WIFI_CHECK_INTERVAL 5000
#define WIFI_SSID "KZ"
#define WIFI_PASS "12345678"

Servo barrierServo;
BlynkTimer timer;
LiquidCrystal_I2C lcd(0x27, 16, 2);

bool wifiConnected = false;

bool barrierOpen = false;
unsigned long barrierCloseTime = 0;

bool blynkManualOpen = false;
unsigned long blynkBarrierTimer = 0;

const int numIrs = 4;
int irPins[numIrs] = { 34, 35, 32, 33 };
int blynkIrPins[numIrs] = { V0, V1, V2, V3 };
bool slotStates[numIrs] = { false };

int redLedPins[numIrs] = { 26, 14, 13, 19 };
int greenLedPins[numIrs] = { 25, 27, 12, 18 };

int lastFreeSlots = -1;
int freeSlots = 0;

bool fireDetected = false;
bool lastFireDetected = false;

void syncAllToBlynk() {
  for (int i = 0; i < numIrs; i++) {
    Blynk.virtualWrite(blynkIrPins[i], slotStates[i] ? 255 : 0);
  }
  Blynk.virtualWrite(V4, freeSlots);
  Blynk.virtualWrite(V5, analogRead(MQ2_PIN));
  Blynk.virtualWrite(V6, fireDetected ? 255 : 0);
  Blynk.virtualWrite(V7, digitalRead(RELAY_PIN) == HIGH ? 255 : 0);
  Blynk.virtualWrite(V8, barrierOpen ? 255 : 0);
}

void onWifiConnected() {
  wifiConnected = true;
  syncAllToBlynk();
}

void onWifiDisconnected() {
  wifiConnected = false;
}

void checkWifiStatus() {
  bool wifiOk = (WiFi.status() == WL_CONNECTED);
  bool blynkOk = Blynk.connected();

  if (!wifiOk) {
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  } else if (!blynkOk) {
    Blynk.connect(500);
  }

  bool currentState = (WiFi.status() == WL_CONNECTED) && Blynk.connected();
  if (currentState && !wifiConnected) {
    onWifiConnected();
  } else if (!currentState && wifiConnected) {
    onWifiDisconnected();
  }
}

void updateLCDSlots(int freeSlots) {
  if (freeSlots == lastFreeSlots) return;
  lastFreeSlots = freeSlots;
  lcd.setCursor(0, 0);
  lcd.print(" Smart Parking  ");
  lcd.setCursor(0, 1);
  if (freeSlots == 0) {
    lcd.print("  BAI XE DAY!   ");
  } else {
    lcd.print("Con trong: ");
    lcd.print(freeSlots);
    lcd.print(" cho");
  }
}

void openBarrier() {
  if (barrierOpen) return;
  barrierServo.write(BARRIER_OPEN_DEG);
  barrierOpen = true;
  Serial.println("Barrier: MO");
  if (wifiConnected) Blynk.virtualWrite(V8, 255);
}

void closeBarrier() {
  barrierServo.write(BARRIER_CLOSE_DEG);
  barrierOpen = false;
  Serial.println("Barrier: DONG");
  if (wifiConnected) Blynk.virtualWrite(V8, 0);
}

void autoBarrier() {
  if (fireDetected) return;

  bool carAtOut = !digitalRead(IR_BARRIER_OUT);
  bool carAtIn = !digitalRead(IR_BARRIER_IN);
  bool carAtBarrier = carAtOut || carAtIn;

  if (blynkManualOpen) {
    if (carAtBarrier) {
      blynkBarrierTimer = millis() + BLYNK_BARRIER_DELAY;
    } else if (millis() >= blynkBarrierTimer) {
      blynkManualOpen = false;
      closeBarrier();
      if (wifiConnected) Blynk.virtualWrite(V9, 0);
    }
    return;
  }


  if (!barrierOpen) {
    if (carAtIn || (carAtOut && freeSlots > 0)) {
      openBarrier();
    }
  }

  if (barrierOpen) {
    if (carAtIn || (carAtOut && freeSlots > 0)) {
      barrierCloseTime = millis() + BARRIER_DELAY;
    } else if (millis() >= barrierCloseTime) {
      closeBarrier();
      lastFreeSlots = -1;
    }
  }
}

void parkingSlots() {
  freeSlots = 0;
  for (int i = 0; i < numIrs; i++) {
    slotStates[i] = !digitalRead(irPins[i]);
    freeSlots += (!slotStates[i]);
    digitalWrite(redLedPins[i], slotStates[i] ? HIGH : LOW);
    digitalWrite(greenLedPins[i], slotStates[i] ? LOW : HIGH);
    if (wifiConnected) {
      Blynk.virtualWrite(blynkIrPins[i], slotStates[i] ? 255 : 0);
    }
  }
  if (wifiConnected) Blynk.virtualWrite(V4, freeSlots);
  if (!fireDetected) updateLCDSlots(freeSlots);
}

void activatePump() {
  digitalWrite(RELAY_PIN, HIGH);
  if (wifiConnected) Blynk.virtualWrite(V7, 255);
  Serial.println("Bom: BAT");
}

void deactivatePump() {
  digitalWrite(RELAY_PIN, LOW);
  if (wifiConnected) Blynk.virtualWrite(V7, 0);
  Serial.println("Bom: TAT");
}

void checkFireAndRespond() {
  int smokeVal = analogRead(MQ2_PIN);
  Serial.print("Khoi: ");
  Serial.println(smokeVal);

  if (wifiConnected) Blynk.virtualWrite(V5, smokeVal);

  if (smokeVal > SMOKE_THRESHOLD_ON) {
    fireDetected = true;
  } else if (fireDetected && smokeVal < SMOKE_THRESHOLD_OFF) {
    fireDetected = false;
  }

  if (fireDetected) {
    digitalWrite(BUZZER_PIN, HIGH);
    activatePump();
    openBarrier();
    lcd.clear();
    Serial.println("CANH BAO CHAY!");
    if (wifiConnected) Blynk.virtualWrite(V6, 255);
    
  } else {
    digitalWrite(BUZZER_PIN, LOW);
    deactivatePump();
    if (lastFireDetected != fireDetected) {
      closeBarrier();
      blynkManualOpen = false;
      if (wifiConnected) Blynk.virtualWrite(V9, 0);
      lastFreeSlots = -1;
    }
    if (wifiConnected) Blynk.virtualWrite(V6, 0);
  }
  lastFireDetected = fireDetected;
}

void setupTimers() {
  timer.setInterval(300L, autoBarrier);
  timer.setInterval(500L, parkingSlots);
  timer.setInterval(1000L, checkFireAndRespond);
  timer.setInterval(WIFI_CHECK_INTERVAL, checkWifiStatus);
}

BLYNK_WRITE(V9) {
  int val = param.asInt();
  if (fireDetected) {
    Serial.println("Fire detected, blocked!");
    if (wifiConnected) Blynk.virtualWrite(V9, 0);
    return;
  }
  if (val == 1) {
    openBarrier();
    blynkManualOpen = true;
    blynkBarrierTimer = millis() + BLYNK_BARRIER_DELAY;
  } else {
    blynkManualOpen = false;
    closeBarrier();
  }
}

void setupPins() {
  for (int i = 0; i < numIrs; i++) {
    pinMode(irPins[i], INPUT);
    pinMode(redLedPins[i], OUTPUT);
    pinMode(greenLedPins[i], OUTPUT);
    digitalWrite(redLedPins[i], LOW);
    digitalWrite(greenLedPins[i], HIGH);
  }
  pinMode(IR_BARRIER_IN, INPUT);
  pinMode(IR_BARRIER_OUT, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);
}

void setup() {
  Serial.begin(115200);

  Wire.begin();
  lcd.init();
  lcd.backlight();

  setupPins();

  barrierServo.attach(SERVO_PIN);
  closeBarrier();

  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Blynk.config(BLYNK_AUTH_TOKEN);
  Blynk.connect(3000);

  wifiConnected = (WiFi.status() == WL_CONNECTED) && Blynk.connected();
  if (wifiConnected) syncAllToBlynk();

  setupTimers();
}

void loop() {
  Blynk.run();
  timer.run();
}
