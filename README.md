# IoT Monitor – Embedded Software Testing

A small, independent testing extension to an ESP32-based IoT monitoring project. It demonstrates manual AT command testing, automated hardware tests using Python and pytest, and MQTT integration testing.

## Demo

### Hardware
![Hardware setup](assets/images/hardware.jpg)

### Manual AT testing
![Manual AT terminal](assets/images/manual-terminal.png)

### Automated test execution
![Automated tests](assets/images/automated-tests.png)

### HTML test report
![HTML report](assets/images/test-report.png)

## Features

- Custom AT command interface over USB/UART on ESP32.
- Independent Tkinter serial test tool for manual commands and automated test execution.
- Functional, negative and out-of-range input tests; validation of device state after invalid commands.
- HTML test reports, optional JUnit XML and UART communication logs.
- Optional MQTT end-to-end test using a separate subscriber and unique payload.

```mermaid
flowchart LR
    GUI[Serial Test Tool] --> AT[Python AT client]
    GUI --> PT[pytest]
    PT --> AT
    AT <-->|USB / UART| ESP[ESP32 + SHT3x]
    ESP -->|Wi-Fi / MQTT| B[MQTT broker]
    B -->|Test payload| PT
    PT --> R[Test reports]
```

The test firmware is a separate copy based on an archived October 2026 version of the monitoring project; the original diploma files are unchanged. The AT interface is custom, not an implementation of a commercial modem or of the full 3GPP standard. No cellular, GNSS or RF testing is claimed.

## 1. Firmware (manual setup)
Use a spare ESP32 with SHT3x (SDA 21, SCL 22, I2C address 0x44). Back up your actual firmware and settings first. Flashing replaces the running program on that board; do not erase flash. The copy uses the original Preferences namespace, so existing configuration and original configuration features remain accessible and can still change settings. Do not attach a test board with a duplicate node ID or static IP to your production/demo network. Use a dedicated test node. Keep deep sleep disabled using the existing IoT Monitor UI/configuration, before testing. Start desktop broker (1884), configure Wi-Fi and broker as in original firmware. Open `firmware/IoT_Monitor_AT/IoT_Monitor_AT.ino` in Arduino IDE, select your actual ESP32 board and install original dependencies (ESP32 board core, PubSubClient, Adafruit SHT31 and its dependencies). Compile before upload. The AT header is included automatically. Firmware compilation and manual AT communication were verified on the test board. Use an isolated lab network: the legacy setup portal uses a fixed demo access-point password, and the MQTT test uses unauthenticated local communication. This is not production security configuration.

## 2. Manual testing (IoT Serial Test Tool or Arduino Serial Monitor)
115200 baud, 8 data bits, no parity, 1 stop bit, no flow control. Use CRLF or LF. Wait until device has booted and is in normal operation. Send one command at a time; close the port before running Python. Existing diagnostic output may appear among responses. AT is serviced in the main loop, boot menu, setup portal and MQTT retry loop; blocking connection attempts can delay responses. Deep sleep and the blocking legacy configuration menu cannot service AT commands.

| Command | Expected response |
|---|---|
| AT | OK |
| ATI | +ID: IoT Monitor ESP32 / OK |
| AT+GMR | +GMR: AT-demo-1.0 / OK |
| AT+WIFI? | +WIFI: CONNECTED or DISCONNECTED / OK |
| AT+IP? | +IP: address / OK |
| AT+RSSI? | +RSSI: dBm / OK, ERROR if disconnected |
| AT+MQTT? | +MQTT: CONNECTED or DISCONNECTED / OK |
| AT+TEMP? | +TEMP: Celsius / OK, ERROR on invalid reading |
| AT+HUM? | +HUM: percent / OK, ERROR on invalid reading |
| AT+INTERVAL? | +INTERVAL: seconds / OK |
| AT+INTERVAL=10 | OK, RAM only, valid range 1–3600 s |
| AT+INTERVAL=-5 | ERROR |
| AT+SLEEP? | +SLEEP: 0 or 1 / OK |
| AT+MQTTPUB=hello | OK if publish accepted locally; topic iotmonitor/test/echo |
| AT+RST | OK then reboot (manual only) |

AT+RSSI? is Wi-Fi RSSI, not cellular AT+CSQ. Sensor range tests are plausibility checks, not calibration. Sleep is query-only to avoid losing UART access. Interval changes do not persist or update desktop metadata. No automatic restart test.

## 3. Python (Windows PowerShell, Python 3.10+)
Open PowerShell inside this extracted folder:
```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe -m serial.tools.list_ports -v
.\.venv\Scripts\python.exe -m pytest test_at_client.py -v
```
With ESP32 running and other serial terminals closed, replace COM5 with the actual port and 192.168.0.100 with the actual broker PC IP:
```powershell
mkdir reports -ErrorAction SilentlyContinue
.\.venv\Scripts\python.exe -m pytest test_module.py -v --port COM5 --broker 192.168.0.100 --html=reports/report.html --self-contained-html --junitxml=reports/results.xml
```
Omit --broker to skip end-to-end MQTT. The broker must allow an unauthenticated LAN test subscriber; no credentials or TLS are implemented in this small demo. Opening COM can reset some boards; if needed allow boot to complete before running (or rerun after the board is ready). A command timeout aborts hardware tests because late responses could be attributed to the wrong command. UART logs can include existing device diagnostics; review logs and firmware for secrets before sharing publicly.

## 4. Desktop test tool

After installing the Python dependencies, launch the GUI on Windows:

```powershell
.\.venv\Scripts\python.exe serial_tool.py
```

Alternatively, double-click `Pokreni_AT_Tool.bat`.

- **Manual AT terminal:** select the serial port and 115200 baud, connect, and send commands. Inspect responses and elapsed times. The tester determines PASS or FAIL. The terminal displays command responses, not continuous unsolicited UART messages.
- **Automated tests:** run the existing pytest suite. The GUI releases its manual serial connection before launching pytest. To include MQTT delivery, enable verification and enter the broker host and port (1884 by default).
- **Reports:** open the generated HTML report and UART log from the GUI. Reconnect after automated testing to resume manual commands.

## 5. Project structure

| File | Purpose |
|---|---|
| `firmware/IoT_Monitor_AT/` | ESP32 firmware and custom AT interface |
| `at_client.py` | Serial transport and response parsing |
| `serial_tool.py` | Tkinter interface |
| `test_module.py` | Hardware test suite |
| `test_at_client.py` | Unit tests using fake serial transport |
| `conftest.py` | pytest options and device fixture |
| `Test_Plan.md` | Test scope and expected outcomes |
| `Bug_Report.md` | Illustrative defect report and observed setup issue |
| `requirements.txt` | Python dependencies |

## 6. Learning order
Read AT_Interface.h (command dispatch), at_client.py (OOP, framing, timeout), test_module.py (assertions, fixtures, negative tests, independent MQTT subscriber), then test_at_client.py (fake serial transport). `OK` is a command result, not automatically a test PASS. `ERROR` is expected for negative tests. MQTT delivery uses a unique token on a dedicated topic, separate from normal sensor telemetry.

## Verification status

| Check | Result |
|---|---|
| ESP32 firmware compilation | Successful |
| Manual AT communication on ESP32 | Successful, reported by the project owner |
| Python unit tests with fake serial transport | 4 passed in development |
| Hardware pytest run, 16 December 2026 | 14 passed, 0 skipped, 0 failed (0.38 s) |
| MQTT end-to-end delivery | Passed in the reported hardware run |
| GUI hardware validation | GUI-launched hardware test suite: 14 passed (reported by project owner); manual GUI checks not separately documented |

The 14 passing hardware tests cover UART, device identification, firmware version, sensor value ranges, Wi-Fi and MQTT status, interval updates, invalid inputs, and end-to-end MQTT delivery. The result was reported by the project owner; raw logs were not independently reviewed. A passing test is evidence of the specified check, not proof of complete device correctness. Generated reports and raw UART logs are excluded from version control because they may include local or sensitive information.
