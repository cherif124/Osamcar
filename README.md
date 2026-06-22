# XiaoCar

A pocket-size, tank-steer RC car you drive straight from your phone browser — no app, no cloud.

The XIAO ESP32-C3 hosts its own Wi-Fi network and serves a dual-stick controller to any browser.
Left stick is the left tread, right stick the right — drag them and the car drives by differential (tank) steering.

**Live showcase:** [car.osamiro.de](https://car.osamiro.de)

![XiaoCar hero](assets/hero-glow.jpeg)

---

## Features

- **Zero install** — connect to Wi-Fi, open the browser, drive
- **Tank steering** — 4× N20 motors, left/right tread independent
- **400 ms failsafe** — motors stop automatically on signal loss
- **Silent PWM** — 20 kHz, inaudible
- **Single client lock** — only one controller at a time
- **mDNS** — reachable at `http://xiaocar.local`
- **3D-printed chassis** — fully printable, 3MF included

---

## Signal Path

```
Phone browser  →  Wi-Fi AP (SSID: XiaoCar)  →  XIAO ESP32-C3
    ↓                                               ↓
Dual-stick UI                              WebSocket :81 parses "L,R" %
                                                    ↓
                                            TB6612FNG dual H-bridge
                                                    ↓
                                            4× N20 gear motors
                                          (left tread ‖ right tread)
```

---

## Hardware

### Components

| Part | Spec | Qty |
|---|---|---|
| XIAO ESP32-C3 | RISC-V, Wi-Fi, 4 MB flash | 1 |
| TB6612FNG | Dual H-bridge motor driver | 1 |
| N20 gear motor | 3 V, 500 rpm | 4 |
| LiPo battery | 3.7 V, 1S | 1 |
| Chassis | 3D-printed (see `hardware/Chassis.3mf`) | 1 |
| Custom PCB | designed in EasyEDA (see `hardware/`) | 1 |
| Wheels | fits N20 shaft | 4 |

### Pin Mapping (XIAO ESP32-C3)

| Function | GPIO | XIAO Pin |
|---|---|---|
| PWMA (right tread) | 2 | D0 |
| AIN1 | 3 | D1 |
| AIN2 | 4 | D2 |
| PWMB (left tread) | 5 | D3 |
| BIN1 | 6 | D4 |
| BIN2 | 7 | D5 |

> **Note:** STBY on the TB6612FNG is hardwired to 3V3 — no GPIO needed.

### Schematic

| Light | Dark |
|---|---|
| ![Schematic light](hardware/schematic-light.png) | ![Schematic dark](hardware/schematic-dark.png) |

PDF versions are in the `hardware/` folder.

### PCB

![PCB 3D render](hardware/pcb-3d.png)

---

## Software

### Prerequisites

- [Arduino IDE](https://www.arduino.cc/en/software) 2.x or PlatformIO
- **Board package:** [arduino-esp32](https://github.com/espressif/arduino-esp32) (core 2.x or 3.x supported)
- **Board selection:** *Seeed XIAO ESP32C3*
- **Library:** `WebSockets` by Markus Sattler (Links2004) — install via Library Manager

### Upload

1. Open `firmware/XiaoCar.ino` in Arduino IDE
2. Select board *XIAO ESP32C3* and the correct COM port
3. Click Upload

### Configuration

In the sketch header you can adjust:

```cpp
static const char* AP_SSID = "XiaoCar";     // Wi-Fi name
static const char* AP_PASS = "12345678";     // Wi-Fi password (min 8 chars)
static const int   PWM_MAX = 220;            // duty cap (220/255 ≈ 3.0V from 3.7V LiPo)
static const unsigned long FAILSAFE_MS = 400; // auto-stop timeout
```

### How It Works

1. ESP32 boots as Wi-Fi Access Point (`XiaoCar`)
2. Phone connects to the network, opens `192.168.4.1`
3. ESP32 serves the controller HTML from flash (PROGMEM)
4. Browser opens WebSocket on port 81
5. Stick movements send `"L,R"` messages (integer percent, -100..100)
6. ESP32 parses values, maps to PWM duty cycle on TB6612FNG
7. If no command arrives for 400 ms → failsafe stops all motors

---

## Controller UI

The controller is served from the ESP32 itself — no external server needed.

- **Landscape only** — portrait shows a rotate prompt
- **Dual vertical sticks** — left = left tread, right = right tread
- **Both up** → forward, **both down** → reverse
- **Split** → pivot turn, **opposite** → spin in place
- **Status LED** — green = connected, red = disconnected (auto-reconnect)
- **Multi-touch** — each stick tracks its own pointer

---

## Repository Structure

```
├── firmware/
│   └── XiaoCar.ino              # Arduino sketch (ESP32-C3)
├── hardware/
│   ├── Chassis.3mf              # 3D-printable chassis
│   ├── osamcar_motor_driver.epro # EasyEDA project file
│   ├── BOM.xlsx                 # Bill of materials
│   ├── schematic-light.png      # Schematic (light theme)
│   ├── schematic-dark.png       # Schematic (dark theme)
│   ├── schematic-light.pdf      # Schematic PDF (light)
│   ├── schematic-dark.pdf       # Schematic PDF (dark)
│   ├── pcb-3d.png               # PCB 3D render
│   └── device-list.png          # Component list from EasyEDA
├── assets/                      # Photos for README
├── .gitignore
├── LICENSE
└── README.md
```

---

## Build Guide

### 1. Print the Chassis

- File: `hardware/Chassis.3mf`
- Material: PLA or PETG
- Layer height: 0.2 mm recommended
- Supports: yes (for motor mounts)

### 2. Assemble Electronics

1. Solder the custom PCB or wire on a breadboard following the schematic
2. Connect 4× N20 motors — left pair in parallel to channel B, right pair to channel A
3. Wire STBY to 3V3 directly
4. Connect LiPo battery

### 3. Flash Firmware

1. Connect XIAO ESP32-C3 via USB-C
2. Install the WebSockets library in Arduino IDE
3. Open `firmware/XiaoCar.ino`, upload
4. Serial monitor should show: `AP XiaoCar gestartet`

### 4. Drive

1. On your phone, connect to Wi-Fi `XiaoCar` (password: `12345678`)
2. Open `192.168.4.1` in your browser
3. Turn phone to landscape
4. Use the two sticks to drive

---

## Links

- **Project showcase:** [car.osamiro.de](https://car.osamiro.de)
- **Arduino WebSockets library:** [Links2004/arduinoWebSockets](https://github.com/Links2004/arduinoWebSockets)
- **XIAO ESP32-C3 wiki:** [Seeed Studio](https://wiki.seeedstudio.com/XIAO_ESP32C3_Getting_Started/)
- **EasyEDA project:** `hardware/osamcar_motor_driver.epro`
