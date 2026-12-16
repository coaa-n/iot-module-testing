#pragma once
#include <math.h>

static void atReply(bool ok) { Serial.println(ok ? "OK" : "ERROR"); }
static void atHandle(const String &cmd) {
  if (cmd == "AT") { atReply(true); return; }
  if (cmd == "ATI") { Serial.println("+ID: IoT Monitor ESP32"); }
  else if (cmd == "AT+GMR") { Serial.println("+GMR: AT-demo-1.0"); }
  else if (cmd == "AT+WIFI?") { Serial.printf("+WIFI: %s\r\n", WiFi.status() == WL_CONNECTED ? "CONNECTED" : "DISCONNECTED"); }
  else if (cmd == "AT+MQTT?") { Serial.printf("+MQTT: %s\r\n", mqtt.connected() ? "CONNECTED" : "DISCONNECTED"); }
  else if (cmd == "AT+IP?") { Serial.print("+IP: "); Serial.println(WiFi.localIP()); }
  else if (cmd == "AT+RSSI?") {
    if (WiFi.status() != WL_CONNECTED) { atReply(false); return; }
    Serial.printf("+RSSI: %ld\r\n", (long)WiFi.RSSI());
  }
  else if (cmd == "AT+TEMP?" || cmd == "AT+HUM?") {
    bool temp = cmd == "AT+TEMP?";
    float value = temp ? sht31.readTemperature() : sht31.readHumidity();
    if (!isfinite(value)) { atReply(false); return; }
    Serial.printf("%s: %.2f\r\n", temp ? "+TEMP" : "+HUM", value);
  }
  else if (cmd == "AT+INTERVAL?") { Serial.printf("+INTERVAL: %lu\r\n", intervalSekundi); }
  else if (cmd.startsWith("AT+INTERVAL=")) {
    String value = cmd.substring(12);
    if (value.length() == 0 || value.length() > 4) { atReply(false); return; }
    for (unsigned int i=0; i<value.length(); i++) {
      if (value[i] < '0' || value[i] > '9') { atReply(false); return; }
    }
    unsigned long seconds = value.toInt();
    if (seconds < 1 || seconds > 3600) { atReply(false); return; }
    intervalSekundi = seconds; // RAM only; reboot restores saved settings.
  }
  else if (cmd == "AT+SLEEP?") { Serial.printf("+SLEEP: %d\r\n", sleepMode ? 1 : 0); }
  else if (cmd == "AT+RST") { atReply(true); Serial.flush(); delay(100); ESP.restart(); return; }
  else if (cmd.startsWith("AT+MQTTPUB=")) {
    String token = cmd.substring(11);
    if (!mqtt.connected() || token.length() == 0 || token.length() > 64) { atReply(false); return; }
    for (unsigned int i=0; i<token.length(); i++) {
      char c = token[i];
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) { atReply(false); return; }
    }
    atReply(mqtt.publish("iotmonitor/test/echo", token.c_str(), false)); return;
  }
  else { atReply(false); return; }
  atReply(true);
}


static bool atPoll() {
  static String line;
  static bool active = false, overflow = false;
  static unsigned long lastByte = 0;
  if (active && millis() - lastByte > 2000) { active=false; overflow=false; line=""; atReply(false); }
  if (!active && Serial.available() && Serial.peek() == 'A') { active=true; lastByte=millis(); }
  if (!active) return false;
  while (Serial.available()) {
    char c = Serial.read(); lastByte=millis();
    if (c == '\r' || c == '\n') {
      if (overflow) atReply(false); else atHandle(line);
      line=""; active=false; overflow=false;
      while (Serial.available() && (Serial.peek() == '\r' || Serial.peek() == '\n')) Serial.read();
      return true;
    }
    if (line.length() < 128) line += c; else overflow=true;
  }
  return true;
}
