🇮🇹 [Italiano](README.md) | 🇬🇧 **English**

# Hardware Log & Reverse Engineering — 2.4GHz Remote Control + ESP32-C3 SuperMini

## 1. Development Environment Setup (VS Code & PlatformIO)
Multi-board workspace configuration for wireless communication between transmitter (remote control) and receiver (ride-on vehicle):
- **Board 1 (Transmitter — HLB 4.5V Remote Control):** `esp32-c3-devkitm-1` (ESP32-C3 SuperMini)
- **Board 2 (Receiver — Vehicle Control Unit):** `esp32dev` (ESP32 DevKit V1)
- **Framework:** Arduino on PlatformIO (VS Code)

---

## 2. Remote Control PCB Reverse Engineering & Repair (4.5V — 3x AAA)
Full diagnostic analysis of the stock remote control PCB using a digital multimeter in continuity mode (`o)))`):

1. **Stock RF IC Bypass (`U1`):** Removal/isolation of the original 2.4GHz radio chip to directly intercept physical user button inputs using *Active-LOW* logic (pulling down to common ground `B-`).
2. **Left Steering Button Continuity Fix (`SW3`):** Identified an open trace on the common ground rail; repaired via a direct jumper wire to the adjacent `GND` line.
3. **Forward Drive Button Continuity Fix (`SW1`):** Identified a broken ground trace between the `SW2` and `SW1` button cluster; resolved by wiring a direct ground jumper from battery pad **`B-`** to the common terminal of `SW1` and verifying the diagonal signal pin.
4. **3-Speed Mechanical Slide Switch Mapping (`1 - 2 - 3`):**
   - Identified the **Common** terminal on the 1st rounded pin from the right (tied to `B-`).
   - **Speed 2:** 3rd rounded pin from the right (`GPIO 0`).
   - **Speed 3:** 2nd rounded pin from the right (`GPIO 1`).
   - **Speed 1:** Detected in firmware by exclusion when neither `GPIO 0` nor `GPIO 1` is pulled to ground.

---

## 3. Final Pinout & Harness Soldering (9 Wires on ESP32-C3 SuperMini)
Direct soldering of 9 flexible hookup wires into the ESP32-C3 SuperMini through-holes (omitting pin headers to keep a low profile inside the remote enclosure):

| ESP32-C3 Pin | Remote PCB Destination | Function / Logic |
| :--- | :--- | :--- |
| **`5V`** | **`B+`** Pad (4.5V from 3x AAA) | Board Power Supply |
| **`G`** | **`B-`** Pad (Battery Ground) | Common `GND` Reference |
| **`2`** | **`SW1`** Signal Pin | Forward Drive (`INPUT_PULLUP`) |
| **`3`** | **`SW2`** Signal Pin | Reverse Drive (`INPUT_PULLUP`) |
| **`4`** | **`SW3`** Signal Pin | Steer Left (`INPUT_PULLUP`) |
| **`5`** | **`SW4`** Signal Pin | Steer Right (`INPUT_PULLUP`) |
| **`6`** | **`SW5` (Brake)** Signal Pin | Emergency Stop / Brake (`INPUT_PULLUP`) |
| **`0`** | Pin 3 from right on `1-2-3` switch | Speed 2 Selector (`INPUT_PULLUP`) |
| **`1`** | Pin 2 from right on `1-2-3` switch | Speed 3 Selector (`INPUT_PULLUP`) |

### Hardware Progress Checklist
- [x] Full PCB continuity mapping and ground trace repairs (`SW3` & `SW1`)
- [x] Original RF IC (`U1`) bypass and 3-speed selector reverse engineering
- [x] Soldering all 9 harness wires onto the ESP32-C3 SuperMini
- [ ] Soldering the 9 harness wires onto the remote PCB pads and insulating the board underside
