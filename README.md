# Audi A3 12V Ride-On — Custom ESP32 & ESP-NOW Control System

Sistema di controllo elettronico e radiocomando personalizzato basato su architettura dual-ESP32 e protocollo wireless **ESP-NOW** a bassa latenza, progettato per sostituire la centralina originale (`XL895R2`) di un'auto elettrica giocattolo per bambini (Audi A3 12V, 3 velocità) introducendo rampe di accelerazione morbide, fail-safe attivo e protezione da inversioni di marcia.

---

## Architettura del Sistema

Il sistema è suddiviso in due unità indipendenti che comunicano direttamente tramite protocollo **ESP-NOW** (Wi-Fi Channel 1) senza necessità di router esterni:

1. **Unità Veicolo (`auto_esp32` — ESP32 DevKit V1):**
   * Riceve i pacchetti di controllo via radio (ogni 30 ms) e legge in parallelo i comandi fisici locali dell'abitacolo (pedale acceleratore, selettore Marcia Avanti/Retromarcia, interruttore modalità Genitore/Bambino).
   * Gestisce la trazione tramite driver ponte-H ad alta corrente **BTS7960** con **soft-start e soft-stop** (rampe PWM progressive) e bloccaggio meccanico/software contro l'inversione brusca di marcia.
   * Pilota il motore dello sterzo tramite driver ponte-H **L298N** con taglio di corrente a finecorsa.
   * Integra un **Fail-Safe automatico** che arresta dolcemente il veicolo in caso di perdita di segnale radio o checksum errato.

2. **Radiocomando (`telecomando_c3` — ESP32-C3 SuperMini):**
   * Retrofit compatto inserito all'interno della scocca del telecomando originale.
   * Acquisisce i pulsanti direzionali (Avanti, Indietro, Sinistra, Destra), il selettore a 3 velocità e il pulsante di arresto d'emergenza (`STOP` con debounce hardware/software).
   * Trasmette pacchetti binari compatti (`ControlPacket` con header `0xA3` e verifica integrità `XOR checksum`) a intervalli regolari di 30 ms.

---

## Mappatura Pin (Pinout)

### 1. Radiocomando — ESP32-C3 SuperMini (`telecomando_c3`)
Tutti gli ingressi utilizzano resistenze `INPUT_PULLUP` interne (attivi verso massa `GND`):

| Funzione | Pin ESP32-C3 | Note |
| :--- | :---: | :--- |
| **Avanti (`FWD`)** | `GPIO 2` | Pulsante direzionale |
| **Indietro (`REV`)** | `GPIO 3` | Pulsante direzionale |
| **Sinistra (`LEFT`)** | `GPIO 4` | Pulsante sterzo |
| **Destra (`RIGHT`)** | `GPIO 5` | Pulsante sterzo |
| **Emergenza (`STOP`)** | `GPIO 6` | Toggle arresto immediato (debounce 40 ms) |
| **Velocità 1 (`SPEED_1`)** | `GPIO 0` | Selettore marcia bassa |
| **Velocità 3 (`SPEED_3`)** | `GPIO 1` | Selettore marcia alta (default: Velocità 2) |
| **LED di Stato** | `GPIO 8` | LED integrato (attivo LOW) |

### 2. Veicolo — ESP32 DevKit V1 (`auto_esp32`)

| Modulo / Funzione | Pin ESP32 | Note Hardware |
| :--- | :---: | :--- |
| **Driver Trazione BTS7960** | `RPWM`, `LPWM`, `EN` | Controllo PWM trazione 12V + condensatore tampone 1000µF 25V |
| **Driver Sterzo L298N** | `IN1`, `IN2`, `ENA` | Controllo motore sterzo anteriore |
| **Comandi Abitacolo** | `GPIO 35` + ingressi digitali | Pull-up esterno da `10kΩ` su `GPIO 35` (Retromarcia) |
| **Alimentazione Logica** | Step-Down `MP1584EN` | Regolato a `5.0V` stabilizzati dalla batteria 12V + condensatore 1000µF |

---

## Struttura del Repository

```text
audi-a3-esp32/
├── auto_esp32/          # Firmware ESP32 DevKit V1 (ricevitore veicolo, PWM, fail-safe)
│   ├── src/main.cpp
│   └── platformio.ini
├── telecomando_c3/      # Firmware ESP32-C3 SuperMini (trasmettitore ESP-NOW)
│   ├── src/main.cpp
│   └── platformio.ini
└── README.md

