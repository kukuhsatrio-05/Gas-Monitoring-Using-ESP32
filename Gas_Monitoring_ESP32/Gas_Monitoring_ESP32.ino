#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Preferences.h>
#include <esp_task_wdt.h>

#define PIN_MQ2         34
#define PIN_LED_AMAN    25
#define PIN_LED_WASPADA 26
#define PIN_LED_BAHAYA  27
#define PIN_BUZZER      18
#define PIN_AKTUATOR    19
#define PIN_BTN_MUTE    4

#define SAMPLE_COUNT    10
#define INTERVAL_BACA   200
#define HYSTERESIS      100
#define WDT_TIMEOUT_SEC 5

LiquidCrystal_I2C lcd(0x27, 16, 2);
Preferences prefs;

enum State { AMAN, WASPADA, BAHAYA };
State state = AMAN;

int threshWaspada = 1200;
int threshBahaya  = 2200;
uint32_t totalInsiden = 0;

int adcBuffer[SAMPLE_COUNT] = {0};
int bufferIndex = 0;
long adcSum = 0;

volatile bool isMuted = false;
volatile unsigned long lastIsr = 0;

unsigned long lastSample = 0;
unsigned long lastAlarm = 0;
bool alarmPhase = false;

// Debounce tombol 250 ms
void IRAM_ATTR onMuteISR() {
  unsigned long now = millis();
  if (state != BAHAYA && now - lastIsr > 250) {
    isMuted = !isMuted;
    lastIsr = now;
  }
}

int readFilteredMQ2() {
  adcSum -= adcBuffer[bufferIndex];
  adcBuffer[bufferIndex] = analogRead(PIN_MQ2);
  adcSum += adcBuffer[bufferIndex];
  bufferIndex = (bufferIndex + 1) % SAMPLE_COUNT;
  return adcSum / SAMPLE_COUNT;
}

// Hysteresis untuk mencegah status berubah di sekitar ambang
void updateState(int value) {
  State prev = state;

  if (value >= threshBahaya) {
    state = BAHAYA;
  } else if (state == BAHAYA && value >= threshBahaya - HYSTERESIS) {
    state = BAHAYA;
  } else if (value >= threshWaspada) {
    state = WASPADA;
  } else if (state != AMAN && value >= threshWaspada - HYSTERESIS) {
    state = WASPADA;
  } else {
    state = AMAN;
  }

  if (state == BAHAYA && prev != BAHAYA) {
    totalInsiden++;
    prefs.putUInt("insiden", totalInsiden);
    isMuted = false;
  }
  if (state == AMAN) isMuted = false;
}

void setBuzzer(int freq) {
  if (freq > 0 && !isMuted) {
    ledcWriteTone(PIN_BUZZER, freq);
  } else {
    ledcWriteTone(PIN_BUZZER, 0);
  }
}

void updateOutput() {
  unsigned long now = millis();

  switch (state) {
    case AMAN:
      digitalWrite(PIN_LED_AMAN, HIGH);
      digitalWrite(PIN_LED_WASPADA, LOW);
      digitalWrite(PIN_LED_BAHAYA, LOW);
      digitalWrite(PIN_AKTUATOR, HIGH);
      setBuzzer(0);
      break;

    case WASPADA:
      digitalWrite(PIN_LED_AMAN, LOW);
      digitalWrite(PIN_LED_WASPADA, HIGH);
      digitalWrite(PIN_LED_BAHAYA, LOW);
      digitalWrite(PIN_AKTUATOR, LOW);
      if (now - lastAlarm >= 600) {
        lastAlarm = now;
        alarmPhase = !alarmPhase;
      }
      setBuzzer(alarmPhase ? 1500 : 0);
      break;

    case BAHAYA:
      digitalWrite(PIN_LED_AMAN, LOW);
      digitalWrite(PIN_LED_WASPADA, LOW);
      digitalWrite(PIN_AKTUATOR, LOW);
      if (now - lastAlarm >= 150) {
        lastAlarm = now;
        alarmPhase = !alarmPhase;
      }
      digitalWrite(PIN_LED_BAHAYA, alarmPhase);
      setBuzzer(alarmPhase ? 2800 : 0);
      break;
  }
}

void updateLCD(int value) {
  const char* ket = (state == AMAN) ? "AMAN" : (state == WASPADA ? "WASPADA" : "BAHAYA");

  char baris1[17];
  char baris2[17];
  snprintf(baris1, sizeof(baris1), "Gas:%-4d Ins:%-3lu", value, (unsigned long)totalInsiden);
  snprintf(baris2, sizeof(baris2), "%-8s %-7s", ket, isMuted ? "MUTE" : "    ");

  lcd.setCursor(0, 0);
  lcd.print(baris1);
  lcd.setCursor(0, 1);
  lcd.print(baris2);
}

void checkSerial() {
  if (!Serial.available()) return;

  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  int sep = cmd.indexOf(':');
  if (sep < 0) return;

  String name = cmd.substring(0, sep);
  int val = cmd.substring(sep + 1).toInt();

  if (name == "SET_WASPADA" && val > 0 && val < threshBahaya) {
    threshWaspada = val;
    prefs.putInt("waspada", val);
    Serial.printf("Ambang waspada = %d\n", val);
  } else if (name == "SET_BAHAYA" && val > threshWaspada && val <= 4095) {
    threshBahaya = val;
    prefs.putInt("bahaya", val);
    Serial.printf("Ambang bahaya = %d\n", val);
  } else {
    Serial.println("Perintah atau nilai tidak valid");
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(50);

  pinMode(PIN_LED_AMAN, OUTPUT);
  pinMode(PIN_LED_WASPADA, OUTPUT);
  pinMode(PIN_LED_BAHAYA, OUTPUT);
  pinMode(PIN_AKTUATOR, OUTPUT);
  pinMode(PIN_BTN_MUTE, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_BTN_MUTE), onMuteISR, FALLING);

  // PWM
  ledcAttach(PIN_BUZZER, 2000, 8);

  prefs.begin("gas", false);
  threshWaspada = prefs.getInt("waspada", 1200);
  threshBahaya  = prefs.getInt("bahaya", 2200);
  totalInsiden  = prefs.getUInt("insiden", 0);

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Deteksi Gas MQ-2");
  lcd.setCursor(0, 1);
  lcd.print("Siap Beroperasi");
  delay(2000);
  lcd.clear();

  Serial.printf("Ambang waspada=%d, bahaya=%d, insiden=%lu\n", threshWaspada, threshBahaya, (unsigned long)totalInsiden);

  // WDT
  esp_task_wdt_config_t wdt = {
    .timeout_ms = WDT_TIMEOUT_SEC * 1000,
    .idle_core_mask = 0,
    .trigger_panic = true
  };
  if (esp_task_wdt_reconfigure(&wdt) == ESP_ERR_INVALID_STATE) {
    esp_task_wdt_init(&wdt);
  }
  esp_task_wdt_add(NULL);
}

void loop() {
  esp_task_wdt_reset();
  checkSerial();

  unsigned long now = millis();
  if (now - lastSample >= INTERVAL_BACA) {
    lastSample = now;
    int value = readFilteredMQ2();
    updateState(value);
    updateLCD(value);
    Serial.printf("ADC:%d Status:%d Mute:%d\n", value, state, isMuted);
  }

  updateOutput();
}
