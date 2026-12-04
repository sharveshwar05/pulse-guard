 
# PulseGuard
## ESP32-Based Benchtop Vascular Flow Model Pump Controller

**Project Type:** Embedded Systems / IoT / Real-Time Control  
**Microcontroller:** ESP32-WROOM-32 DevKit  
**Framework:** ESP-IDF v5.4.5  
**Programming Language:** C  
**Development Environment:** Windows 10 + ESP-IDF PowerShell  
**Project Status:** Functional Engineering Prototype

---

## 1. Project Overview

PulseGuard is an ESP32-based benchtop vascular flow-model pump controller designed to demonstrate pressure monitoring, pump control, real-time data acquisition, and basic safety shutdown functionality.

The system reads an analog input from a potentiometer used as a simulated pressure sensor. The analog reading is converted into a simulated pressure value in mmHg.

The ESP32 processes the pressure readings, updates the display information, controls a DC pump through a MOSFET driver, and monitors configurable safety limits.

The system also transmits structured telemetry over UART for external monitoring and data logging using Python.

**Important:** PulseGuard is an engineering assessment prototype. It is not a medical device and must not be used for diagnosis, treatment, patient monitoring, or clinical applications.

---

## 2. Project Objectives

The main objectives are:

- Develop an ESP32-based pump control system.
- Acquire analog pressure-simulation data.
- Convert ADC readings into pressure values.
- Implement moving-average filtering.
- Estimate systolic and diastolic values from the simulated signal.
- Control a DC pump using PWM.
- Implement START and STOP commands.
- Provide LOW, MEDIUM, and HIGH operating presets.
- Implement pressure-limit monitoring and automatic pump shutdown.
- Store operating settings using Non-Volatile Storage (NVS).
- Implement periodic telemetry transmission.
- Visualize and log pressure readings using Python.

---

## 3. Hardware Components

| Component | Purpose |
|---|---|
| ESP32-WROOM-32 DevKit | Main controller |
| 12V R385 DC pump | Flow-model pump |
| IRLZ44N MOSFET | Low-side pump switching |
| Flyback diode (1N4007 used in prototype) | Motor transient suppression |
| 10kΩ potentiometer | Simulated pressure sensor |
| 100Ω resistor | MOSFET gate series resistor |
| 10kΩ resistor | MOSFET gate pull-down |
| 1kΩ resistor | ADC input series resistor |
| 0.1µF capacitor | ADC input filtering |
| 12V, 1A adapter | Pump power supply |
| LEDs | Status and pressure-level indication |
| Push button | RUN/STOP control |

The ESP32 is powered through USB, while the pump uses a separate 12V supply. Both supplies share a common ground.

The actual pump startup and stall currents, MOSFET thermal performance, and flyback diode suitability have not been independently verified.

---

## 4. ESP32 Pin Configuration

| GPIO | Function |
|---|---|
| GPIO25 | Pump PWM output |
| GPIO34 | Analog pressure input |
| GPIO4 | RUN/STOP push button |
| GPIO26 | Green status LED |
| GPIO27 | Red status LED |
| GPIO18 | Pressure LED 1 |
| GPIO19 | Pressure LED 2 |
| GPIO21 | Pressure LED 3 |
| GPIO22 | Pressure LED 4 |

### Analog Pressure Input

The potentiometer provides an adjustable analog voltage to GPIO34.

The firmware uses:
- ADC unit: ADC1
- ADC channel: ADC1_CHANNEL_6
- ADC resolution: 12-bit
- ADC range: 0–4095
- Configured attenuation: 12 dB

The firmware uses a nominal linear conversion:

\[
P = \frac{ADC}{4095}\times 300
\]

Where:

- \(P\) = simulated pressure in mmHg
- ADC = analog-to-digital converter reading

This is an assumed simulation scale, not a calibrated pressure measurement.

---

## 5. Hardware Connection Overview

### Pump Driver

The pump is controlled through an IRLZ44N N-channel MOSFET using a low-side switching configuration.

| Connection | Destination |
|---|---|
| ESP32 GPIO25 | 100Ω resistor → MOSFET Gate |
| MOSFET Gate | 10kΩ resistor → GND |
| MOSFET Source | Common GND |
| MOSFET Drain | Pump negative terminal |
| Pump positive terminal | +12V supply |
| Adapter negative terminal | Common GND |

### Flyback Diode

The diode is connected across the pump terminals:

- Cathode (banded end) → +12V / pump positive
- Anode → pump negative / MOSFET Drain

### Pressure Input

- Potentiometer output → 1kΩ resistor → GPIO34
- 0.1µF capacitor → ADC input to GND
- Potentiometer ground → ESP32 GND

Verify component pinouts and electrical ratings against their datasheets before using or modifying the circuit.

Never connect the 12V pump supply directly to ESP32 GPIO pins or the 3.3V rail.

---

## 6. Firmware Architecture

The firmware is divided into separate modules.

| File | Responsibility |
|---|---|
| main.c | Main application, sampling, control loop and telemetry |
| hardware.c / hardware.h | GPIO, ADC, button and LED handling |
| pump.c / pump.h | PWM pump control |
| safety.c / safety.h | Pressure-limit checks and safety-trip handling |
| settings.c / settings.h | Persistent settings using NVS |
| commands.c / commands.h | Command-related module files |
| CMakeLists.txt | ESP-IDF build configuration |

### Main Application

The main application coordinates all system functions.

It performs:
1. Hardware initialization.
2. Persistent settings loading.
3. Timer initialization.
4. ADC acquisition.
5. Pressure conversion.
6. Safety checking.
7. Moving-average filtering.
8. Beat measurement estimation.
9. Button processing.
10. PWM calculation.
11. LED updates.
12. UART telemetry transmission.
13. Watchdog servicing.

### Sampling Timer

The firmware uses an ESP-IDF GPTimer.

| Parameter | Value |
|---|---|
| Sampling frequency | 200 Hz |
| Sampling interval | 5 ms |
| Timer resolution | 1 MHz |
| Timer alarm | 5000 ticks |

The control task waits for timer notifications rather than continuously polling the ADC.

### Moving Average Filter

A moving-average filter uses 10 samples to smooth the simulated pressure signal.

\[
P_{filtered} =
\frac{1}{N}\sum_{i=1}^{N}P_i
\]

Where \(N=10\).

### Systolic and Diastolic Estimation

The firmware tracks signal peaks and minimum values to estimate systolic and diastolic pressure values.

These are basic signal-derived estimates from the simulated input, not clinically validated blood-pressure measurements.

---

## 7. Pump Control

The pump is controlled using ESP32 LEDC PWM.

| Parameter | Value |
|---|---|
| PWM GPIO | GPIO25 |
| PWM frequency | 20 kHz |
| PWM resolution | 10-bit |
| Maximum duty | 1023 |

### Operating Presets

| Preset | Maximum PWM |
|---|---:|
| LOW | 25% |
| MEDIUM | 50% |
| HIGH | 75% |

The selected preset limits the maximum requested PWM duty.

The pump is stopped when:
- The system is in STOP mode.
- A safety trip is active.
- The ADC reading is invalid.
- A STOP command is received.

---

## 8. Safety Monitoring

PulseGuard implements basic firmware-level pressure-limit monitoring.

The default configured pressure limit is:

**250 mmHg**

The corresponding ADC threshold is calculated using the assumed 0–300 mmHg conversion.

The safety logic checks the raw ADC reading before filtering.

When the pressure limit is exceeded:
1. The safety state is set to TRIPPED.
2. The RUN state is disabled.
3. The pump is commanded to stop.
4. The red status LED is activated.
5. A safety alert is printed.

A reset is accepted only when the ADC reading is below the configured threshold.

The safety implementation is intended for prototype demonstration. It does not establish a verified shutdown response time or medical safety performance.

---

## 9. UART Command Interface

The system accepts commands through the ESP32 serial interface.

| Command | Function |
|---|---|
| START | Start the system if no safety trip is active |
| STOP | Stop the pump |
| STATUS | Display current system status |
| RESET | Request safety reset |
| LOW | Select LOW preset |
| MEDIUM | Select MEDIUM preset |
| HIGH | Select HIGH preset |
| PRESET | Display selected preset |
| HELP | Display available commands |

Commands are case-normalized before processing.

The button connected to GPIO4 also toggles RUN/STOP when no safety trip is active.

---

## 10. Serial Monitor Display

The human-readable pressure status is designed to print only when one of its displayed values changes.

Example:

```text
Pressure: 0.0 mmHg | Level: 0/4 | PWM: 0% | Mode: STOP | Safety: NORMAL | Preset: HIGH
```

The displayed fields are:

- Pressure: Current simulated pressure.
- Level: Pressure LED level out of four.
- PWM: Applied pump duty percentage.
- Mode: RUN or STOP.
- Safety: NORMAL or TRIPPED.
- Preset: LOW, MEDIUM or HIGH.

Repeated identical status lines are suppressed.

---

## 11. CSV Telemetry

The ESP32 transmits structured CSV telemetry at a nominal rate of 5 Hz.

### CSV Header

```csv
CSV_HEADER,timestamp_ms,adc,pressure_mmhg,filtered_mmhg,systolic_mmhg,diastolic_mmhg,level,pwm_percent,mode,safety,preset
```

### Example CSV Row

```csv
CSV,716,0,0.00,0.00,0.00,0.00,0,0,STOP,NORMAL,HIGH
```

### CSV Field Description

| Field | Description |
|---|---|
| timestamp_ms | Elapsed timestamp in milliseconds |
| adc | Raw ADC reading |
| pressure_mmhg | Converted pressure |
| filtered_mmhg | Filtered pressure |
| systolic_mmhg | Estimated systolic value |
| diastolic_mmhg | Estimated diastolic value |
| level | Pressure LED level |
| pwm_percent | Applied PWM percentage |
| mode | RUN or STOP |
| safety | NORMAL or TRIPPED |
| preset | Selected operating preset |

CSV telemetry remains separate from the human-readable pressure display.

The CSV format is designed for parsing by the Python monitoring application.

---

## 12. Python Live Monitoring

The project includes a Python application named:

`live_monitor.py`

It receives CSV telemetry through the ESP32 serial connection.

### Python Dependencies

- Python 3.11
- pyserial
- Matplotlib
- PySide6

### Install Dependencies

```powershell
python -m pip install pyserial matplotlib PySide6
```

### Run the Live Monitor

```powershell
python live_monitor.py
```

### Monitoring Features

The Python application:
- Connects to the ESP32 through COM10.
- Uses a baud rate of 115200.
- Reads CSV telemetry.
- Extracts timestamp and ADC readings.
- Converts ADC readings into simulated pressure.
- Displays a live pressure graph.
- Uses a 0–300 mmHg graph range.
- Stores recent readings in `pressure_log.csv`.

The current logger maintains the latest 20 samples.

**Important:** Only one application should own COM10 at a time. Close the ESP-IDF serial monitor before starting the Python live monitor.

---

## 13. Data Logging

The monitoring application stores pressure data in:

`pressure_log.csv`

The log format is:

```csv
timestamp,adc,pressure_mmhg
716,0,0.00
1496,0,0.00
2276,0,0.00
```

The CSV data can be opened using:
- Microsoft Excel
- LibreOffice Calc
- Python
- Other CSV-compatible tools

---

## 14. Development Environment

### Development Platform

- Operating System: Windows 10
- ESP-IDF: v5.4.5
- Python: 3.11.2
- Serial Interface: COM10
- USB-to-UART: CP210x
- Build System: CMake
- Firmware Language: C

### Project Directory

```text
D:\PROJECT\PulseGuard
```

### Project Structure

```text
PulseGuard/
│
├── CMakeLists.txt
├── sdkconfig
│
├── main/
│   ├── CMakeLists.txt
│   ├── main.c
│   ├── hardware.c
│   ├── hardware.h
│   ├── pump.c
│   ├── pump.h
│   ├── commands.c
│   ├── commands.h
│   ├── safety.c
│   ├── safety.h
│   ├── settings.c
│   └── settings.h
│
├── tests/
│   └── test_pulseguard.py
│
├── live_monitor.py
├── plot_pressure.py
├── pressure_log.csv
│
└── README.md
```

---

## 15. Build Instructions

Open the ESP-IDF PowerShell terminal.

Navigate to the project:

```powershell
cd D:\PROJECT\PulseGuard
```

Build the firmware:

```powershell
idf.py build
```

### Flash the ESP32

```powershell
idf.py -p COM10 flash
```

### Open Serial Monitor

```powershell
idf.py -p COM10 monitor
```

### Exit Serial Monitor

Press:

```text
Ctrl + ]
```

Close the serial monitor before starting the Python application.

---

## 16. Testing Performed

The following tests have been reported as completed during prototype development.

| Test | Reported Result |
|---|---|
| ESP32 USB communication | Passed |
| Firmware flashing | Passed |
| Serial monitor | Passed |
| GPIO button | Passed |
| Potentiometer ADC input | Passed |
| Status LEDs | Passed |
| Pressure-level LEDs | Passed |
| PWM generation | Passed |
| Pump MOSFET control | Passed |
| Physical pump STOP behavior | Passed |
| 200 Hz timer initialization | Passed |
| Button debounce | Passed |
| LOW/MEDIUM/HIGH presets | Passed |
| NVS preset restoration | Passed |
| Safety trip test | Passed |
| Safety reset test | Passed |
| Maximum PWM enforcement | Passed |
| UART command validation | Passed |
| Python live graph | Passed |
| CSV logging | Passed |
| Python unit tests | 7/7 passed |

These are development test results reported by the project developer. They do not constitute independent verification, hardware qualification, or clinical validation.

---

## 17. Known Limitations

1. The potentiometer is a pressure-sensor simulator, not a real pressure transducer.
2. The pressure conversion uses an assumed linear 0–300 mmHg scale.
3. ADC calibration and measurement accuracy have not been independently verified.
4. Systolic and diastolic values are simple signal-derived estimates.
5. The system is not designed or validated for human use.
6. Pump startup and stall currents have not been independently measured.
7. MOSFET thermal performance has not been qualified.
8. Flyback diode suitability for the pump and PWM operating conditions has not been independently verified.
9. A nominal 200 Hz sampling rate does not prove a shutdown response time of 50 ms or less.
10. The current Python logger retains only the latest 20 readings rather than maintaining an unlimited historical log.

---

## 18. Future Improvements

Possible future development includes:

- Integration of a calibrated pressure transducer.
- Improved signal processing and beat detection.
- Hardware current monitoring.
- Independent hardware emergency-stop circuit.
- More comprehensive fault detection.
- Long-term CSV data logging.
- Improved graphical user interface.
- Automated test coverage.
- Hardware performance and thermal validation.
- Independent verification of safety response.

---

## 19. Disclaimer

PulseGuard is an educational and engineering assessment prototype developed for demonstrating embedded systems programming, sensor simulation, PWM control, real-time sampling, UART communication, and basic safety logic.

**NOT FOR MEDICAL USE.**

This project has not been clinically validated, certified, or approved as a medical device. It must not be connected to a person or used to make medical decisions.

---



**End of Documentation**
