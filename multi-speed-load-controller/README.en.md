# 🔌 Multi-Speed Load Controller

🌐 [Українська версія](./README.md) | 📂 [Back to Main](../README.en.md)

---

### 📋 Project Overview

This module is designed for the safe control of devices that feature multiple operating windings or power stages. Control is handled via tactile buttons, and power switching is executed using electromagnetic relays.

#### 💡 Applications:

- **Kitchen Range Hoods** (switching between 3 motor speeds).
- **Domestic & Industrial Fans** (speed management).
- **Multi-stage Electric Heaters / Heating Elements** (step-by-step power regulation).
- **HVAC Systems** (heating, ventilation, and air conditioning).

---

---

### ⚙️ Operating Logic & Hardware Protection

The primary danger when controlling multi-speed motors is the risk of simultaneously applying power to two different windings (due to code glitches or welded relay contacts). This causes counter-currents and an immediate short circuit (SC) inside the motor.

This project implements a **robust three-level protection system**:

1.  **Software Interlock:** Before activating any speed, the code explicitly turns off all other digital relay outputs (pins).
2.  **Safe Interlocking Delay (Deadtime):** Switching between modes enforces a 150-300 ms pause. This allows the electric arc on the relay contacts to fully extinguish.
3.  **Hardware Interlock (Daisy-Chaining):** The most reliable protection method. The power line (or relay coil supply line) is routed sequentially from the previous relay to the next via the **NC (Normally Closed)** and **COM (Common)** contacts. If Relay 1 is active, it physically breaks the power circuit for Relay 2 and Relay 3. Even if the MCU crashes and signals all relays at once, a short circuit is physically impossible.

---

### 📖 User Guide (Operation Algorithm)

The device is controlled using momentary tactile buttons. The circuit follows this operational sequence:

- **Activating Speed 1:** Pressing the first button engages Relay 1 and turns on LED Indicator 1.
- **Switching to Speed 2:** Pressing the second button disengages Relay 1, and LED 1 turns off. Following the safe deadtime pause, Relay 2 engages, and Indicator 2 lights up.
- **Switching to Speed 3:** Pressing the third button disengages Relay 2, and LED 2 turns off. After the deadtime pause, Relay 3 engages, and Indicator 3 lights up.
- **Turning Off:** Re-pressing the active speed button turns off the current relay and shuts off the indicator.
- **Backlight Control:** A separate tactile button acts as a toggle trigger—each press alternates between turning the auxiliary work zone lighting/backlight on or off.
- **Automatic Off-Timer:** The device features a built-in auto-shutdown function. Activating any speed triggers a **30-minute timer**. Once this duration elapses, the controller automatically cuts power to all relays and turns the system off.

💡 **Indication note**: While the operating logic remains identical in both versions, in Version 1 the LEDs are illuminated via a direct command from the microcontroller. In Version 2, they are physically powered by the same line that drives the active relay coil, meaning they light up automatically whenever voltage appears across the relay.

### 🗂️ Variants & Electronics

The project is split into two hardware variants, each located in its respective subfolder:

#### 🔹 Version 1: Discrete Indication (`/v1-discrete-leds`)

- **Key Feature:** Each status LED is wired to an individual microcontroller pin.
- **Advantage:** Flexible software control over brightness or LED transition effects.
- **Schematic:**
  ![Version 1 Schematic](./v1-discrete-leds/scheme_v1.png)
- **Simulation:** [Run Project in Wokwi](https://wokwi.com/projects/465019241829411841)

#### 🔹 Version 2: Pin-Saving Indication (`/v2-hardware-leds`)

- **Key Feature:** LEDs are wired in parallel with the relay control lines (e.g., downstream of a ULN2003 driver).
- **Advantage:** Saves valuable MCU pins. The LED lights up automatically whenever power is applied to the relay coil.
- **Schematic:**
  ![Version 2 Schematic](./v2-hardware-leds/scheme_v2.png)
- **Simulation:** [Run Project in Wokwi](https://wokwi.com/projects/465341803953105921)

---

### 🚀 Roadmap

- Add Infrared (IR) or 433 MHz RF remote control support.
- Implement Wi-Fi/Bluetooth control for the ESP32-based variant.
