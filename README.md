🇮🇹 **Italiano** | 🇬🇧 [English](README.en.md)

# Log Hardware & Reverse Engineering — Telecomando 2.4GHz + ESP32-C3 SuperMini

## 1. Setup Ambiente di Sviluppo (VS Code & PlatformIO)
Configurazione del workspace multi-board per la comunicazione wireless tra trasmettitore (telecomando) e ricevitore (veicolo):
- **Board 1 (Trasmettitore — Telecomando HLB 4.5V):** `esp32-c3-devkitm-1` (ESP32-C3 SuperMini)
- **Board 2 (Ricevitore — Unità controllo veicolo):** `esp32dev` (ESP32 DevKit V1)
- **Framework:** Arduino su PlatformIO (VS Code)

---

## 2. Reverse Engineering & Ripristino PCB Telecomando (4.5V — 3x AAA)
Analisi completa della scheda originale del telecomando con multimetro in modalità continuità (`o)))`):

1. **Esclusione IC originale (`U1`):** Rimozione/isolamento del chip radio originale per intercettare direttamente i segnali fisici dei comandi utente in logica *Active-LOW* (chiusura verso massa comune `B-`).
2. **Ripristino continuità tasto Sinistra (`SW3`):** Individuata interruzione della pista comune di massa; risolto tramite ponticello diretto verso la linea `GND` adiacente.
3. **Ripristino continuità tasto Avanti (`SW1`):** Individuata interruzione della pista di massa tra il gruppo `SW2` e `SW1`; risolto tramite cablaggio diretto dalla piazzola batteria **`B-`** al polo comune di `SW1` e verifica del polo segnale in diagonale.
4. **Mappatura selettore meccanico velocità (`1 - 2 - 3`):**
   - Individuato il piedino **Comune** sul 1° pin tondeggiante da destra (già collegato a `B-`).
   - **Velocità 2:** 3° pin tondeggiante da destra (`GPIO 0`).
   - **Velocità 3:** 2° pin tondeggiante da destra (`GPIO 1`).
   - **Velocità 1:** Rilevata via firmware per esclusione quando né `GPIO 0` né `GPIO 1` risultano chiusi a massa.

---

## 3. Pinout Definitivo & Saldatura Cablaggio (9 Fili su ESP32-C3 SuperMini)
Saldatura diretta dei 9 conduttori flessibili nei fori passanti dell'ESP32-C3 SuperMini (senza pin header per mantenere il profilo ribassato dentro il guscio):

| Pin ESP32-C3 | Destinazione PCB Telecomando | Funzione / Logica |
| :--- | :--- | :--- |
| **`5V`** | Piazzola **`B+`** (4.5V da 3x AAA) | Alimentazione scheda |
| **`G`** | Piazzola **`B-`** (Massa batteria) | Riferimento comune `GND` |
| **`2`** | Polo segnale **`SW1`** | Marcia Avanti (`INPUT_PULLUP`) |
| **`3`** | Polo segnale **`SW2`** | Marcia Indietro (`INPUT_PULLUP`) |
| **`4`** | Polo segnale **`SW3`** | Sterzo Sinistra (`INPUT_PULLUP`) |
| **`5`** | Polo segnale **`SW4`** | Sterzo Destra (`INPUT_PULLUP`) |
| **`6`** | Polo segnale **`SW5` (Brake)** | Freno / Stop emergenza (`INPUT_PULLUP`) |
| **`0`** | Pin 3 da destra selettore `1-2-3` | Selettore Velocità 2 (`INPUT_PULLUP`) |
| **`1`** | Pin 2 da destra selettore `1-2-3` | Selettore Velocità 3 (`INPUT_PULLUP`) |

<<<<<<< Updated upstream
=======
# Log Hardware & Reverse Engineering — Telecomando 2.4GHz + ESP32-C3 SuperMini

## 1. Setup Ambiente di Sviluppo (VS Code & PlatformIO)
Configurazione del workspace multi-board per la comunicazione wireless tra trasmettitore (telecomando) e ricevitore (veicolo):
- **Board 1 (Trasmettitore — Telecomando HLB 4.5V):** `esp32-c3-devkitm-1` (ESP32-C3 SuperMini)
- **Board 2 (Ricevitore — Unità controllo veicolo):** `esp32dev` (ESP32 DevKit V1)
- **Framework:** Arduino su PlatformIO (VS Code)

---

## 2. Reverse Engineering & Ripristino PCB Telecomando (4.5V — 3x AAA)
Analisi completa della scheda originale del telecomando con multimetro in modalità continuità (`o)))`):

1. **Esclusione IC originale (`U1`):** Rimozione/isolamento del chip radio originale per intercettare direttamente i segnali fisici dei comandi utente in logica *Active-LOW* (chiusura verso massa comune `B-`).
2. **Ripristino continuità tasto Sinistra (`SW3`):** Individuata interruzione della pista comune di massa; risolto tramite ponticello diretto verso la linea `GND` adiacente.
3. **Ripristino continuità tasto Avanti (`SW1`):** Individuata interruzione della pista di massa tra il gruppo `SW2` e `SW1`; risolto tramite cablaggio diretto dalla piazzola batteria **`B-`** al polo comune di `SW1` e verifica del polo segnale in diagonale.
4. **Mappatura selettore meccanico velocità (`1 - 2 - 3`):**
   - Individuato il piedino **Comune** sul 1° pin tondeggiante da destra (già collegato a `B-`).
   - **Velocità 2:** 3° pin tondeggiante da destra (`GPIO 0`).
   - **Velocità 3:** 2° pin tondeggiante da destra (`GPIO 1`).
   - **Velocità 1:** Rilevata via firmware per esclusione quando né `GPIO 0` né `GPIO 1` risultano chiusi a massa.

---

## 3. Pinout Definitivo & Saldatura Cablaggio (9 Fili su ESP32-C3 SuperMini)
Saldatura diretta dei 9 conduttori flessibili nei fori passanti dell'ESP32-C3 SuperMini (senza pin header per mantenere il profilo ribassato dentro il guscio):

| Pin ESP32-C3 | Destinazione PCB Telecomando | Funzione / Logica |
| :--- | :--- | :--- |
| **`5V`** | Piazzola **`B+`** (4.5V da 3x AAA) | Alimentazione scheda |
| **`G`** | Piazzola **`B-`** (Massa batteria) | Riferimento comune `GND` |
| **`2`** | Polo segnale **`SW1`** | Marcia Avanti (`INPUT_PULLUP`) |
| **`3`** | Polo segnale **`SW2`** | Marcia Indietro (`INPUT_PULLUP`) |
| **`4`** | Polo segnale **`SW3`** | Sterzo Sinistra (`INPUT_PULLUP`) |
| **`5`** | Polo segnale **`SW4`** | Sterzo Destra (`INPUT_PULLUP`) |
| **`6`** | Polo segnale **`SW5` (Brake)** | Freno / Stop emergenza (`INPUT_PULLUP`) |
| **`0`** | Pin 3 da destra selettore `1-2-3` | Selettore Velocità 2 (`INPUT_PULLUP`) |
| **`1`** | Pin 2 da destra selettore `1-2-3` | Selettore Velocità 3 (`INPUT_PULLUP`) |

>>>>>>> Stashed changes
### Stato Avanzamento Hardware
- [x] Mappatura completa PCB con multimetro e ripristino piste `SW3` e `SW1`
- [x] Esclusione logica originale `U1` e mappatura selettore 3 velocità
- [x] Saldatura a stagno dei 9 cavi sull'ESP32-C3 SuperMini
<<<<<<< Updated upstream
- [ ] Saldatura dei 9 cavi sulle rispettive piazzole del PCB telecomando e isolamento retro schedina
=======
- [ ] Saldatura dei 9 cavi sulle rispettive piazzole del PCB telecomando e isolamento retro schedinao
>>>>>>> Stashed changes
