# IoT Monitor | Embedded Software Testing

A hardware-based testing extension to an ESP32 IoT monitoring system. The project demonstrates manual AT command testing, Python test automation, firmware validation and end-to-end MQTT communication using a physical ESP32 with an SHT3x temperature and humidity sensor.

![Python](https://img.shields.io/badge/Python-3.13-3776AB)
![ESP32](https://img.shields.io/badge/Hardware-ESP32-E7352C)
![pytest](https://img.shields.io/badge/Testing-pytest-0A9EDC)
![Hardware test run](https://img.shields.io/badge/Hardware%20tests-14%2F14%20passed-2E7D32)

## Test results

**14 of 14 hardware tests passed** in the recorded run on December 16, 2026 (pytest console: 0.38 s). The suite was executed from the desktop test tool on a physical ESP32, with MQTT delivery verification enabled.

| Passed | Failed | Skipped |
| :---: | :---: | :---: |
| 14 | 0 | 0 |

| Test coverage | Verification |
| --- | --- |
| UART communication | AT response and device identification |
| Firmware | Expected firmware version |
| SHT3x sensor | Temperature and humidity value ranges |
| Wi-Fi | Connection status, IP address and RSSI |
| MQTT | Connection status and independent delivery check |
| Configuration | Interval update, readback and restoration |
| Negative testing | Unknown command and invalid interval values; unchanged device state |

The suite includes eight functional hardware tests, five parameterized negative tests and one MQTT delivery test. Four additional Python unit tests exercise response parsing with a fake serial transport. Sensor checks validate plausible ranges, not measurement accuracy or calibration. The badge above describes a recorded hardware run, not a live CI status.

## Demo

### Automated testing

![Automated test execution](assets/images/automated-tests.png)

### Manual AT terminal

![Manual AT commands](assets/images/manual-terminal.png)

### HTML test report

The generated pytest-html report records individual results and execution times.

![HTML report showing 14 passing hardware tests](assets/images/test-report.png)

### Hardware setup

<p align="center">
  <img src="assets/images/hardware.jpg" alt="ESP32 development board with SHT3x sensor connected through USB" width="340">
</p>

Device under test (DUT): ESP32 development board, SHT3x sensor over I2C, and USB-to-UART connection to the host PC.

*Screenshots are from actual device testing. The hardware identifier and local filesystem path are redacted for privacy; test results are unchanged.*

## Features

- Custom AT command interface implemented in ESP32 firmware (C++).
- Manual serial testing with a Tkinter desktop tool.
- Reusable Python AT client with response parsing and timeouts.
- Automated hardware validation using pytest, including negative and out-of-range input tests.
- UART communication logs, HTML reports and optional JUnit XML output.
- MQTT end-to-end validation using a separate subscriber and a unique test payload.

## System architecture

```mermaid
flowchart LR
    GUI[Python desktop tool] --> AT[AT client / pySerial]
    GUI --> PT[pytest suite]
    PT --> AT
    AT <-->|USB / UART| ESP[ESP32 + SHT3x]
    ESP -->|Wi-Fi / MQTT publish| B[Local MQTT broker]
    B -->|MQTT subscriber| PT
    PT --> R[HTML report / UART log]
```

The firmware is a separate test version of the original IoT Monitor project. Its AT interface is a custom demonstration protocol, not a complete 3GPP or commercial modem command implementation.

## AT command reference

| Command | Purpose |
| --- | --- |
| `AT` | Check communication |
| `ATI` | Read device identity |
| `AT+GMR` | Read firmware version |
| `AT+WIFI?` | Check Wi-Fi status |
| `AT+IP?` | Read IP address |
| `AT+RSSI?` | Read Wi-Fi RSSI in dBm |
| `AT+MQTT?` | Check MQTT connection |
| `AT+MQTTPUB=hello` | Publish an alphanumeric test payload |
| `AT+TEMP?` | Read temperature in °C |
| `AT+HUM?` | Read relative humidity in % |
| `AT+INTERVAL?` | Read measurement interval |
| `AT+INTERVAL=10` | Set interval to 10 seconds (RAM only; 1–3600 s) |
| `AT+SLEEP?` | Read Deep Sleep setting |
| `AT+RST` | Restart the device (manual only) |
| `AT+INVALID` | Unsupported command; expected `ERROR` |

Example of a successful configuration test:

```text
TX: AT+INTERVAL=10
RX: OK
TX: AT+INTERVAL?
RX: +INTERVAL: 10
RX: OK
```

A negative test passes when an invalid command returns the expected `ERROR` and the previous configuration remains unchanged. The automated interval test restores the original setting after its check.

## Technologies

| Component | Technology |
| --- | --- |
| Embedded firmware | ESP32, Arduino C++ |
| Sensor interface | I2C, SHT3x |
| Device communication | UART / USB, AT commands, pySerial |
| Networking | Wi-Fi, MQTT, PubSubClient, paho-mqtt |
| Test automation | Python, pytest, pytest-html |
| Desktop interface | Tkinter |
| Version control | Git, GitHub |

## Getting started

### 1. Hardware and firmware

- ESP32 development board with an SHT3x sensor (I2C address `0x44`; SDA GPIO 21, SCL GPIO 22).
- Arduino IDE with the ESP32 board package, PubSubClient and Adafruit SHT31 library (including dependencies).
- Local Wi-Fi network and running MQTT broker (default port `1884`).

Open `firmware/IoT_Monitor_AT/IoT_Monitor_AT.ino`, select your actual board, compile and upload to a dedicated test device. Configure the device to use your Wi-Fi and broker through the existing IoT Monitor setup. Keep Deep Sleep disabled during tests.

Back up your original firmware and settings before flashing. The test copy uses the original Preferences namespace; flashing changes the running firmware and existing configuration mechanisms can change saved settings. Avoid duplicate node IDs or static IP addresses. Use an isolated lab network: the legacy setup portal uses a fixed demonstration AP password, and the MQTT test uses unauthenticated local communication.

### 2. Python environment (Windows PowerShell)

```powershell
git clone https://github.com/coaa-n/iot-module-testing.git
cd iot-module-testing
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe -m serial.tools.list_ports -v
```

### 3. Launch the desktop tool

```powershell
.\.venv\Scripts\python.exe serial_tool.py
```

Alternatively, run `Pokreni_AT_Tool.bat`.

- **Manual AT terminal:** choose the correct COM port and 115200 baud (8N1, no flow control, CRLF), connect and send a command.
- **Automated tests:** enable MQTT delivery verification and provide the broker address and port if required. Select **Run all tests**. The GUI releases its manual serial connection before starting pytest.
- **Reports:** open the HTML report or UART log from the automated tests tab. Reconnect to resume manual commands.

Close other serial tools before testing. The manual terminal displays command responses rather than continuously monitoring all unsolicited UART messages.

### 4. Run tests from the command line

Unit tests (no device required):

```powershell
.\.venv\Scripts\python.exe -m pytest test_at_client.py -v
```

Hardware tests, including MQTT delivery:

```powershell
New-Item -ItemType Directory -Force reports | Out-Null
.\.venv\Scripts\python.exe -m pytest test_module.py -v --port COM4 --broker 127.0.0.1 --mqtt-port 1884 --html=reports/report.html --self-contained-html
```

Replace `COM4` with the actual port and `127.0.0.1` with your broker address if the broker runs elsewhere. Omit `--broker` to skip the MQTT delivery test. The device must be awake and connected to the intended broker. The test subscriber waits for subscription acknowledgement and verifies a matching unique, non-retained payload on `iotmonitor/test/echo`.

Generated reports and logs are stored locally under `reports/` and excluded from Git.

## Project structure

```text
iot-module-testing/
├── assets/images/              # Hardware and demonstration screenshots
├── firmware/IoT_Monitor_AT/    # ESP32 firmware and AT interface
├── at_client.py                # UART transport and AT response handling
├── serial_tool.py              # Tkinter desktop application
├── test_module.py              # Hardware and MQTT tests
├── test_at_client.py           # Unit tests using fake serial transport
├── conftest.py                 # pytest fixtures and CLI options
├── requirements.txt           # Python dependencies
├── Pokreni_AT_Tool.bat         # Windows launcher
├── AT_Tool_Uputstvo.txt        # Desktop tool instructions
├── Test_Plan.md                # Test plan
├── Bug_Report.md               # Bug reporting example and setup issue
└── README.md
```

## Test documentation

- [Test plan](Test_Plan.md) — test cases and expected results.
- [Bug report](Bug_Report.md) — defect reporting example and observed serial-port setup issue.

## Scope and limitations

This is an educational, independent portfolio project focused on embedded software testing. The original monitoring project remains separate. It does not implement cellular, SIM/eSIM, GNSS or RF validation, and it is not intended as production firmware. The reported passing tests establish the specified checks under the tested conditions, not complete device correctness. The MQTT test uses local, unauthenticated communication; TLS and credential management are outside the current scope. Deep Sleep is query-only in the AT interface; the automatic suite does not test sleep or reboot behavior.
