// =====================================================================
//  AUTO (ricevitore) - ESP32 DevKit V1
//  - Trazione: BTS7960   - Sterzo: TB6612FNG
//  - Comandi via ESP-NOW broadcast dal telecomando (priorita' assoluta)
//  - Comandi locali: pedale + leva marce (F1/F2/F3/B)
// =====================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif
#ifndef ESP_ARDUINO_VERSION_MAJOR
#define ESP_ARDUINO_VERSION_MAJOR 2
#endif

// ---------------------------- PIN ------------------------------------
// BTS7960 (trazione)
static const uint8_t PIN_RPWM  = 25;
static const uint8_t PIN_LPWM  = 26;
static const uint8_t PIN_EN    = 27;   // R_EN + L_EN
// TB6612FNG (sterzo)
static const uint8_t PIN_PWMA  = 32;
static const uint8_t PIN_AIN1  = 33;
static const uint8_t PIN_AIN2  = 18;
static const uint8_t PIN_STBY  = 19;
// Ingressi locali (attivi LOW verso GND)
static const uint8_t PIN_PEDAL = 14;
static const uint8_t PIN_F1    = 12;   // strapping: non deve MAI essere tirato HIGH esternamente al boot
static const uint8_t PIN_F2    = 13;
static const uint8_t PIN_F3    = 15;   // strapping: LOW al boot silenzia solo il log di avvio
static const uint8_t PIN_B     = 35;   // solo input, pull-up esterno 10k
// Varie
static const uint8_t PIN_BATT  = 34;   // partitore 33k / 10k
static const uint8_t PIN_LED   = 2;    // LED connessione

// ---------------------------- PARAMETRI ------------------------------
static const uint8_t  WIFI_CHANNEL        = 1;      // deve coincidere con il telecomando
static const uint8_t  PACKET_HEADER       = 0xA3;
static const uint32_t LINK_TIMEOUT_MS     = 250;    // watchdog telecomando

static const uint32_t PWM_FREQ            = 20000;  // 20 kHz
static const uint8_t  PWM_BITS            = 10;
static const uint32_t PWM_MAX             = (1u << PWM_BITS) - 1;

static const float    RAMP_UP_MS          = 900.0f; // soft-start 0 -> 100%
static const float    RAMP_DOWN_MS        = 350.0f; // soft-stop 100% -> 0
static const uint32_t DEADTIME_MS         = 300;    // pausa a zero prima di invertire

static const float    SPEED_PCT[4]        = {0.0f, 45.0f, 70.0f, 100.0f}; // indice = marcia/modo
static const float    REVERSE_MAX_PCT     = 45.0f;

static const uint8_t  STEER_DUTY_PCT      = 100;    // potenza motore sterzo
static const uint32_t STEER_STALL_MS      = 1400;   // anti-stallo

static const uint32_t INPUT_DEBOUNCE_MS   = 20;
static const uint32_t TELEMETRY_MS        = 500;

static const float    BATT_DIVIDER        = (33.0f + 10.0f) / 10.0f; // 4.3
static const float    BATT_CAL            = 1.00f;  // correzione fine (misura col tester)

// ---------------------------- PACCHETTO ------------------------------
typedef struct __attribute__((packed)) {
  uint8_t header;          // 0xA3
  int8_t  throttle;        // -1, 0, 1
  int8_t  steering;        // -1, 0, 1
  uint8_t max_speed_mode;  // 1, 2, 3
  uint8_t emergency_stop;  // 0/1
  uint8_t checksum;        // XOR dei byte precedenti
} ControlPacket;

// Dati condivisi con la callback ESP-NOW (task WiFi)
static portMUX_TYPE  rxMux = portMUX_INITIALIZER_UNLOCKED;
static ControlPacket rxPacket;
static volatile uint32_t rxLastMs   = 0;
static volatile bool     rxEverSeen = false;
static uint32_t rxCount = 0;           // scritti solo dal task WiFi (lettura 32 bit atomica)
static uint32_t rxBad   = 0;

// ---------------------------- PWM (compat. core 2.x / 3.x) -----------
struct PwmOut { uint8_t pin; uint8_t ch; };
static const PwmOut PWM_R = {PIN_RPWM, 0};
static const PwmOut PWM_L = {PIN_LPWM, 1};
static const PwmOut PWM_S = {PIN_PWMA, 2};

static void pwmBegin(const PwmOut &p) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(p.pin, PWM_FREQ, PWM_BITS);
#else
  ledcSetup(p.ch, PWM_FREQ, PWM_BITS);
  ledcAttachPin(p.pin, p.ch);
#endif
}

static void pwmWrite(const PwmOut &p, uint32_t duty) {
  if (duty > PWM_MAX) duty = PWM_MAX;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(p.pin, duty);
#else
  ledcWrite(p.ch, duty);
#endif
}

// ---------------------------- INGRESSI DEBOUNCED ---------------------
struct DebouncedInput {
  uint8_t  pin;
  bool     stable;     // true = attivo (LOW)
  bool     lastRaw;
  uint32_t lastChange;
};
static DebouncedInput inPedal = {PIN_PEDAL, false, false, 0};
static DebouncedInput inF1    = {PIN_F1,    false, false, 0};
static DebouncedInput inF2    = {PIN_F2,    false, false, 0};
static DebouncedInput inF3    = {PIN_F3,    false, false, 0};
static DebouncedInput inB     = {PIN_B,     false, false, 0};

static void updateInput(DebouncedInput &in, uint32_t now) {
  bool raw = (digitalRead(in.pin) == LOW);
  if (raw != in.lastRaw) { in.lastRaw = raw; in.lastChange = now; }
  if (now - in.lastChange >= INPUT_DEBOUNCE_MS) in.stable = raw;
}

// ---------------------------- STATO ----------------------------------
enum DriveMode { MODE_LOCAL, MODE_REMOTE, MODE_REMOTE_ESTOP, MODE_LINK_LOST };
static const char *MODE_NAMES[] = {"LOCALE", "TELECOMANDO", "STOP EMERG.", "LINK PERSO"};

static DriveMode driveMode       = MODE_LOCAL;
static bool      linkWasOk       = false;
static bool      localLockout    = true;   // serve rilasciare il pedale prima di partire
static bool      remoteLockout   = false;  // dopo STOP serve throttle=0 prima di ripartire

static float     tractionTarget  = 0.0f;   // % con segno (+ avanti, - indietro)
static float     tractionCurrent = 0.0f;   // % con segno, applicato al motore
static int8_t    lastDir         = 0;      // ultima direzione prima di arrivare a zero
static uint32_t  zeroSinceMs     = 0;

static int8_t    steerCmd        = 0;
static int8_t    steerPrevCmd    = 0;
static uint32_t  steerStartMs    = 0;
static bool      steerStalled    = false;

static uint32_t  lastLoopMs      = 0;
static uint32_t  lastTelemetryMs = 0;
static const char *localGearName = "N";

// ---------------------------------------------------------------------
static uint8_t computeChecksum(const ControlPacket &p) {
  const uint8_t *b = reinterpret_cast<const uint8_t *>(&p);
  uint8_t cs = 0;
  for (size_t i = 0; i < sizeof(ControlPacket) - 1; i++) cs ^= b[i];
  return cs;
}

static void handlePacket(const uint8_t *data, int len) {
  if (len != (int)sizeof(ControlPacket)) { rxBad++; return; }
  ControlPacket p;
  memcpy(&p, data, sizeof(p));
  if (p.header != PACKET_HEADER || p.checksum != computeChecksum(p) ||
      p.throttle < -1 || p.throttle > 1 || p.steering < -1 || p.steering > 1 ||
      p.max_speed_mode < 1 || p.max_speed_mode > 3 || p.emergency_stop > 1) {
    rxBad++;
    return;
  }
  portENTER_CRITICAL(&rxMux);
  rxPacket   = p;
  rxLastMs   = millis();
  rxEverSeen = true;
  rxCount++;
  portEXIT_CRITICAL(&rxMux);
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void onDataRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  (void)info;
  handlePacket(data, len);
}
#else
static void onDataRecv(const uint8_t *mac, const uint8_t *data, int len) {
  (void)mac;
  handlePacket(data, len);
}
#endif

static inline int8_t signOf(float v) { return (v > 0.01f) ? 1 : (v < -0.01f) ? -1 : 0; }

// ---------------------------- TRAZIONE -------------------------------
static void applyTraction() {
  uint32_t duty = (uint32_t)(fabsf(tractionCurrent) * PWM_MAX / 100.0f + 0.5f);
  if (tractionCurrent > 0.01f)       { pwmWrite(PWM_L, 0); pwmWrite(PWM_R, duty); }
  else if (tractionCurrent < -0.01f) { pwmWrite(PWM_R, 0); pwmWrite(PWM_L, duty); }
  else                               { pwmWrite(PWM_R, 0); pwmWrite(PWM_L, 0); } // freno low-side
}

// Freno istantaneo, senza rampa
static void brakeNow(uint32_t now) {
  int8_t d = signOf(tractionCurrent);
  if (d != 0) { lastDir = d; zeroSinceMs = now; }
  tractionTarget  = 0.0f;
  tractionCurrent = 0.0f;
  applyTraction();
}

// Rampe soft-start / soft-stop + dead-time all'inversione
static void updateTraction(uint32_t now, uint32_t dtMs) {
  const float upStep   = 100.0f * dtMs / RAMP_UP_MS;
  const float downStep = 100.0f * dtMs / RAMP_DOWN_MS;

  int8_t curDir = signOf(tractionCurrent);
  int8_t tgtDir = signOf(tractionTarget);

  if (curDir == 0) {
    tractionCurrent = 0.0f;
    if (tgtDir != 0) {
      bool inverting = (lastDir != 0 && tgtDir != lastDir);
      if (!inverting || (now - zeroSinceMs) >= DEADTIME_MS) {
        float mag = fminf(upStep, fabsf(tractionTarget));
        tractionCurrent = tgtDir * mag;
      }
    }
  } else if (tgtDir == curDir) {
    float cur = fabsf(tractionCurrent), tgt = fabsf(tractionTarget);
    if (cur < tgt)      cur = fminf(cur + upStep, tgt);
    else if (cur > tgt) cur = fmaxf(cur - downStep, tgt);
    tractionCurrent = curDir * cur;
  } else {
    // target zero o direzione opposta: prima si scende a zero
    float cur = fabsf(tractionCurrent) - downStep;
    if (cur <= 0.0f) {
      lastDir = curDir;
      zeroSinceMs = now;
      tractionCurrent = 0.0f;
    } else {
      tractionCurrent = curDir * cur;
    }
  }
  applyTraction();
}

// ---------------------------- STERZO ---------------------------------
static void steerOutput(int8_t dir) {
  if (dir > 0)      { digitalWrite(PIN_AIN1, HIGH); digitalWrite(PIN_AIN2, LOW); }
  else if (dir < 0) { digitalWrite(PIN_AIN1, LOW);  digitalWrite(PIN_AIN2, HIGH); }
  else              { digitalWrite(PIN_AIN1, LOW);  digitalWrite(PIN_AIN2, LOW); }  // folle
  pwmWrite(PWM_S, dir != 0 ? (uint32_t)STEER_DUTY_PCT * PWM_MAX / 100 : 0);
}

static void updateSteering(uint32_t now) {
  if (steerCmd != steerPrevCmd) {
    steerPrevCmd = steerCmd;
    steerStartMs = now;
    steerStalled = false;
  }
  if (steerCmd != 0 && !steerStalled && (now - steerStartMs) >= STEER_STALL_MS) {
    steerStalled = true;
    Serial.println("[STERZO] Anti-stallo: PWM sterzo disattivato");
  }
  steerOutput(steerStalled ? 0 : steerCmd);
}

// ---------------------------- LOGICA COMANDI -------------------------
static float speedForDir(int8_t dir, uint8_t mode) {
  if (dir == 0) return 0.0f;
  float pct = SPEED_PCT[mode];
  if (dir < 0) pct = fminf(pct, REVERSE_MAX_PCT);
  return dir * pct;
}

static void updateControl(uint32_t now) {
  ControlPacket p;
  uint32_t lastRx;
  bool seen;
  portENTER_CRITICAL(&rxMux);
  p = rxPacket; lastRx = rxLastMs; seen = rxEverSeen;
  portEXIT_CRITICAL(&rxMux);

  bool linkOk = seen && (now - lastRx) < LINK_TIMEOUT_MS;

  if (linkOk) {
    // ---------- TELECOMANDO: priorita' assoluta su pedale/leva ----------
    linkWasOk    = true;
    localLockout = true;            // al ritorno in locale serve rilasciare il pedale
    if (p.emergency_stop) {
      driveMode     = MODE_REMOTE_ESTOP;
      remoteLockout = true;
      brakeNow(now);
      steerCmd = 0;
      return;
    }
    driveMode = MODE_REMOTE;
    if (remoteLockout && p.throttle == 0) remoteLockout = false;
    tractionTarget = remoteLockout ? 0.0f : speedForDir(p.throttle, p.max_speed_mode);
    steerCmd = p.steering;
    return;
  }

  if (linkWasOk) {
    // ---------- Watchdog scattato: frenata immediata ----------
    linkWasOk = false;
    driveMode = MODE_LINK_LOST;
    brakeNow(now);
    steerCmd = 0;
    Serial.println("[LINK] Timeout telecomando: frenata, passo ai comandi locali");
  }

  // ---------- COMANDI LOCALI: pedale + leva ----------
  if (driveMode != MODE_LINK_LOST || !inPedal.stable) driveMode = MODE_LOCAL;
  steerCmd = 0;

  int active = inF1.stable + inF2.stable + inF3.stable + inB.stable;
  int8_t dir = 0; uint8_t gear = 0;
  if (active == 1) {
    if (inF1.stable)      { dir = 1;  gear = 1; localGearName = "F1"; }
    else if (inF2.stable) { dir = 1;  gear = 2; localGearName = "F2"; }
    else if (inF3.stable) { dir = 1;  gear = 3; localGearName = "F3"; }
    else                  { dir = -1; gear = 1; localGearName = "B";  }
  } else {
    localGearName = (active == 0) ? "N" : "ERR";   // piu' marce insieme = folle
  }

  if (!inPedal.stable) localLockout = false;
  tractionTarget = (inPedal.stable && !localLockout && gear) ? speedForDir(dir, gear) : 0.0f;
}

// ---------------------------- BATTERIA / LED -------------------------
static float readBatteryV() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_BATT);
  return (sum / 16.0f) / 1000.0f * BATT_DIVIDER * BATT_CAL;
}

static void updateLed(uint32_t now) {
  switch (driveMode) {
    case MODE_REMOTE:       digitalWrite(PIN_LED, HIGH); break;             // fisso
    case MODE_REMOTE_ESTOP: digitalWrite(PIN_LED, (now / 100) % 2); break;  // veloce
    default:                digitalWrite(PIN_LED, (now / 1000) % 2); break; // lento
  }
}

static void printTelemetry() {
  Serial.printf("[%s] target:%+6.1f%% uscita:%+6.1f%% | sterzo:%+d%s | leva:%s pedale:%d | "
                "batt:%.2fV | rx:%lu err:%lu\n",
                MODE_NAMES[driveMode], tractionTarget, tractionCurrent,
                steerCmd, steerStalled ? "(STALLO)" : "",
                localGearName, inPedal.stable ? 1 : 0,
                readBatteryV(), (unsigned long)rxCount, (unsigned long)rxBad);
}

// ---------------------------------------------------------------------
void setup() {
  // Uscite in stato sicuro il prima possibile
  pinMode(PIN_EN, OUTPUT);   digitalWrite(PIN_EN, LOW);
  pinMode(PIN_STBY, OUTPUT); digitalWrite(PIN_STBY, LOW);
  pinMode(PIN_AIN1, OUTPUT); digitalWrite(PIN_AIN1, LOW);
  pinMode(PIN_AIN2, OUTPUT); digitalWrite(PIN_AIN2, LOW);
  pinMode(PIN_LED, OUTPUT);  digitalWrite(PIN_LED, LOW);

  pwmBegin(PWM_R); pwmBegin(PWM_L); pwmBegin(PWM_S);
  pwmWrite(PWM_R, 0); pwmWrite(PWM_L, 0); pwmWrite(PWM_S, 0);

  pinMode(PIN_PEDAL, INPUT_PULLUP);
  pinMode(PIN_F1, INPUT_PULLUP);
  pinMode(PIN_F2, INPUT_PULLUP);
  pinMode(PIN_F3, INPUT_PULLUP);
  pinMode(PIN_B, INPUT);           // GPIO35: nessun pull-up interno, serve quello esterno
  analogSetPinAttenuation(PIN_BATT, ADC_11db);

  Serial.begin(115200);
  delay(200);

  digitalWrite(PIN_EN, HIGH);      // BTS7960 abilitato (PWM a 0 = freno)
  digitalWrite(PIN_STBY, HIGH);    // TB6612 attivo

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  Serial.printf("\nAuto ESP32 - MAC %s - canale %u\n", WiFi.macAddress().c_str(), WIFI_CHANNEL);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ERRORE: esp_now_init fallito, riavvio...");
    delay(1000);
    ESP.restart();
  }
  esp_now_register_recv_cb(onDataRecv);

  uint32_t now = millis();
  for (DebouncedInput *in : {&inPedal, &inF1, &inF2, &inF3, &inB}) {
    in->lastRaw = in->stable = (digitalRead(in->pin) == LOW);
    in->lastChange = now;
  }
  lastLoopMs = now;
}

void loop() {
  uint32_t now = millis();
  uint32_t dt  = now - lastLoopMs;
  if (dt == 0) return;
  lastLoopMs = now;

  updateInput(inPedal, now);
  updateInput(inF1, now);
  updateInput(inF2, now);
  updateInput(inF3, now);
  updateInput(inB, now);

  updateControl(now);
  if (driveMode != MODE_REMOTE_ESTOP) updateTraction(now, dt);
  updateSteering(now);
  updateLed(now);

  if (now - lastTelemetryMs >= TELEMETRY_MS) {
    lastTelemetryMs = now;
    printTelemetry();
  }
}
