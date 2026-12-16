# Test Plan – IoT Monitor AT extension
Objective: verify UART command behaviour and Wi-Fi/MQTT integration on a dedicated ESP32.
Environment: ESP32 + SHT3x, normal (non-sleeping) mode, stable Wi-Fi, local broker port 1884, Python 3.10+, IoT Serial Test Tool or Arduino Serial Monitor.
Entry: firmware compiled and flashed; device configured; broker running; serial port free.

| ID | Test | Expected |
|---|---|---|
| TC01 | AT | OK |
| TC02 | ATI | Correct device ID |
| TC03 | AT+GMR | Demo version |
| TC04 | AT+TEMP? | Finite value within -40 to 125 C |
| TC05 | AT+HUM? | 0 to 100 percent |
| TC06 | Wi-Fi/IP/RSSI queries | Connected, valid nonzero IP, plausible RSSI |
| TC07 | MQTT status | CONNECTED |
| TC08 | Set and query interval | Matches new value; restore original RAM value |
| TC09–13 | Unknown command, zero, negative, too high, text | ERROR; unchanged interval |
| TC14 | Publish unique token | Independent subscriber receives matching non-retained message |

Exit: all applicable hardware cases pass; document any skipped, aborted or failed cases. Save UART log and reports. Negative cases pass when the expected error is returned. No sensor calibration, RF measurements, cellular or GNSS coverage.

## Recorded execution
On 16 December 2026, an initial run recorded 13 passed and 1 skipped (TC14, broker argument omitted). A subsequent GUI-launched hardware run reported 14 passed in 0.38 s, including TC14; no failures or skips. Results are based on the project owner’s supplied pytest console output.
