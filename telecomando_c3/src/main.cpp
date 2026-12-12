// =====================================================================
//  TELECOMANDO - ESP32-C3 SuperMini
//  Invia via ESP-NOW (broadcast) lo stato dei comandi ogni 30 ms.
// =====================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

// ---------------------------- PIN ------------------------------------
static const uint8_t PIN_FWD     = 2;   // Avanti
static const uint8_t PIN_REV     = 3;   // Indietro
static const uint8_t PIN_LEFT    = 4;   // Sinistra
static const uint8_t PIN_RIGHT   = 5;   // Destra
static const uint8_t PIN_STOP    = 6;   // STOP (pulsante, toggle)
static const uint8_t PIN_SPEED_1 = 0;   // Selettore velocita' pos.1
static const uint8_t PIN_SPEED_3 = 1;   // Selettore velocita' pos.3
static const uint8_t PIN_LED     = 8;   // LED di stato (sulla SuperMini e' attivo LOW)

static const bool LED_ACTIVE_LOW = true;

// ---------------------------- PARAMETRI ------------------------------
static const uint8_t  WIFI_CHANNEL     = 1;    // deve coincidere con l'auto
static const uint32_t SEND_INTERVAL_MS = 30;
static const uint32_t DEBOUNCE_MS      = 40;
static const uint32_t PRINT_INTERVAL_MS = 500;

// ---------------------------- PACCHETTO ------------------------------
static const uint8_t PACKET_HEADER = 0xA3;

typedef struct __attribute__((packed)) {
  uint8_t header;          // 0xA3
  int8_t  throttle;        // -1 indietro, 0 fermo, 1 avanti
  int8_t  steering;        // -1 sinistra, 0 dritto, 1 destra
  uint8_t max_speed_mode;  // 1, 2, 3
  uint8_t emergency_stop;  // 0/1
  uint8_t checksum;        // XOR di tutti i byte precedenti
} ControlPacket;

static const uint8_t BROADCAST_ADDR[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// ---------------------------- STATO ----------------------------------
static bool     emergencyStop = false;
static bool     stopStableState = HIGH;     // stato debounced del pulsante STOP
static bool     stopLastReading = HIGH;
static uint32_t stopLastChangeMs = 0;

static uint32_t lastSendMs  = 0;
static uint32_t lastPrintMs = 0;
static uint32_t sendOk = 0, sendErr = 0;
static ControlPacket pkt;

// ---------------------------------------------------------------------
static uint8_t computeChecksum(const ControlPacket &p) {
  const uint8_t *b = reinterpret_cast<const uint8_t *>(&p);
  uint8_t cs = 0;
  for (size_t i = 0; i < sizeof(ControlPacket) - 1; i++) cs ^= b[i];
  return cs;
}

static inline bool pressed(uint8_t pin) { return digitalRead(pin) == LOW; }

static void setLed(bool on) {
  digitalWrite(PIN_LED, (on ^ LED_ACTIVE_LOW) ? HIGH : LOW);
}

// Pulsante STOP: debounce + toggle sul fronte di pressione
static void updateStopButton() {
  bool reading = digitalRead(PIN_STOP);
  uint32_t now = millis();
  if (reading != stopLastReading) {
    stopLastReading = reading;
    stopLastChangeMs = now;
  }
  if ((now - stopLastChangeMs) >= DEBOUNCE_MS && reading != stopStableState) {
    stopStableState = reading;
    if (stopStableState == LOW) {          // fronte di pressione
      emergencyStop = !emergencyStop;
      Serial.printf("[STOP] Emergenza %s\n", emergencyStop ? "ATTIVA" : "DISATTIVATA");
    }
  }
}

static int8_t axis(bool positive, bool negative) {
  if (positive == negative) return 0;      // nessuno o entrambi premuti -> 0
  return positive ? 1 : -1;
}

static uint8_t readSpeedMode() {
  bool p1 = pressed(PIN_SPEED_1);
  bool p3 = pressed(PIN_SPEED_3);
  if (p1 && !p3) return 1;
  if (p3 && !p1) return 3;
  return 2;                                // posizione centrale (o stato anomalo)
}

static void buildPacket() {
  pkt.header         = PACKET_HEADER;
  pkt.throttle       = axis(pressed(PIN_FWD), pressed(PIN_REV));
  pkt.steering       = axis(pressed(PIN_RIGHT), pressed(PIN_LEFT));
  pkt.max_speed_mode = readSpeedMode();
  pkt.emergency_stop = emergencyStop ? 1 : 0;
  if (emergencyStop) {                     // in emergenza non si inviano comandi di moto
    pkt.throttle = 0;
    pkt.steering = 0;
  }
  pkt.checksum = computeChecksum(pkt);
}

// LED: acceso fisso = normale, lampeggio veloce = STOP attivo,
//      lampeggio lento = errore invio ESP-NOW
static void updateLed(bool lastSendFailed) {
  uint32_t now = millis();
  if (emergencyStop)       setLed((now / 100) % 2);
  else if (lastSendFailed) setLed((now / 500) % 2);
  else                     setLed(true);
}

// ---------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_FWD, INPUT_PULLUP);
  pinMode(PIN_REV, INPUT_PULLUP);
  pinMode(PIN_LEFT, INPUT_PULLUP);
  pinMode(PIN_RIGHT, INPUT_PULLUP);
  pinMode(PIN_STOP, INPUT_PULLUP);
  pinMode(PIN_SPEED_1, INPUT_PULLUP);
  pinMode(PIN_SPEED_3, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  setLed(false);

  stopLastReading = stopStableState = digitalRead(PIN_STOP);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);
  // Alcune SuperMini hanno un'antenna scadente: se il link e' instabile
  // provare a ridurre la potenza, es. WiFi.setTxPower(WIFI_POWER_8_5dBm);

  Serial.printf("\nTelecomando C3 - MAC %s - canale %u\n",
                WiFi.macAddress().c_str(), WIFI_CHANNEL);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ERRORE: esp_now_init fallito, riavvio...");
    delay(1000);
    ESP.restart();
  }

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BROADCAST_ADDR, 6);
  peer.channel = WIFI_CHANNEL;
  peer.ifidx   = WIFI_IF_STA;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) {
    Serial.println("ERRORE: aggiunta peer broadcast fallita");
  }
}

void loop() {
  static bool lastSendFailed = false;
  uint32_t now = millis();

  updateStopButton();

  if (now - lastSendMs >= SEND_INTERVAL_MS) {
    lastSendMs = now;
    buildPacket();
    esp_err_t r = esp_now_send(BROADCAST_ADDR, reinterpret_cast<const uint8_t *>(&pkt), sizeof(pkt));
    lastSendFailed = (r != ESP_OK);
    if (lastSendFailed) sendErr++; else sendOk++;
  }

  updateLed(lastSendFailed);

  if (now - lastPrintMs >= PRINT_INTERVAL_MS) {
    lastPrintMs = now;
    Serial.printf("THR:%+d STR:%+d VEL:%u STOP:%u | inviati:%lu errori:%lu\n",
                  pkt.throttle, pkt.steering, pkt.max_speed_mode, pkt.emergency_stop,
                  (unsigned long)sendOk, (unsigned long)sendErr);
  }
}
