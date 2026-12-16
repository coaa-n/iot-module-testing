# Example bug report (hypothetical, not observed)
Title: Negative measurement interval accepted by AT interface
Environment: ESP32 AT-demo, UART 115200, normal mode
Precondition: AT+INTERVAL? returns 5.
Steps:
1. Send AT+INTERVAL=-5.
2. Send AT+INTERVAL?.
Expected: ERROR; interval remains 5.
Hypothetical actual: OK; interval changes.
Impact: Invalid scheduler configuration.
Suggested severity: Major (subject to actual impact).
Evidence: attach actual UART log and test report after reproducing.
Status: Training example only; not an actual defect found in this firmware.

## Observed test environment incident (not a firmware defect)

**Title:** Serial port access denied during hardware test setup

**Environment:** Windows, ESP32 USB-UART connection, pytest and pySerial.

**Expected:** The device fixture opens the selected COM port and test cases execute.

**Actual:** All 14 cases reported setup ERROR; pySerial raised PermissionError (Access is denied). No AT command was sent by the test suite.

**Resolution:** After troubleshooting serial port access, the next run completed with 13 PASS and 1 SKIP. A later hardware run completed with 14 PASS, including MQTT delivery. A competing serial application was suspected but not independently confirmed.

**Classification:** Test environment issue; not evidence of a firmware defect.
