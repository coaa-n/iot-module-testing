#include <WiFi.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Wire.h>
#include <PubSubClient.h>
#include <Preferences.h>
#include "Adafruit_SHT31.h"
#include "esp_sleep.h"

// =====================================================
// OBJEKTI
// =====================================================

Preferences preferences;
Adafruit_SHT31 sht31;

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);


// =====================================================
// KONFIGURACIJA
// =====================================================

String ssid = "";
String password = "";

String brokerIp = "";

String nodeId = "node1";

String staticIpStr = "192.168.0.201";
q
// true = DHCP (ruter dodeljuje IP); false = rucna/staticna IP.
// Za vec konfigurisane uredjaje cuvamo stari rezim dok se ne ukljuci DHCP.
bool dhcpEnabled = false;

String gatewayStr = "192.168.0.1";
String subnetStr  = "255.255.255.0";
String dnsStr     = "192.168.0.1";

// Interval u sekundama
unsigned long intervalSekundi = 5;

// Sleep mode
bool sleepMode = false;

// Zastavica za bezbedan restart nakon MQTT konfiguracije
bool restartRequested = false;


// =====================================================
// MQTT
// =====================================================

const int BROKER_PORT = 1884;

// Automatsko pronalazenje MQTT brokera na lokalnoj mrezi.
const uint16_t DISCOVERY_PORT = 37021;
const unsigned long DISCOVERY_TIMEOUT_MS = 1800;
const char DISCOVERY_REQUEST[] = "IOT_MONITOR_DISCOVER_V1";

// Samo aktivna adresa u RAM-u; brokerIp ostaje sacuvan u Preferences.
String aktivniBrokerIp = "";

// Prva konfiguracija: Wi-Fi pristupna tacka + lokalni portal na 192.168.4.1.
// Test password: promeniti u jedinstvenu sifru po uredjaju pre prodaje.
const char WIFI_SETUP_AP_PASSWORD[] = "IoTMonitor123!";
const uint8_t WIFI_SETUP_DNS_PORT = 53;
const unsigned long WIFI_SETUP_TEST_TIMEOUT_MS = 15000;
const unsigned long WIFI_SETUP_RESTART_DELAY_MS = 4000;
const unsigned long WIFI_RETRY_PAUSE_MS = 2500;
WebServer wifiSetupWeb(80);
DNSServer wifiSetupDns;
String wifiSetupSuffix;
String wifiSetupNetwork;
String wifiPendingSsid, wifiPendingPass, wifiPendingNode;
String wifiSetupState = "ready";
String wifiSetupStatus = "Unesi podatke kućnog Wi-Fi-ja.";
bool wifiSetupTesting = false;
bool wifiSetupRebooting = false;
unsigned long wifiSetupTestStarted = 0;
unsigned long wifiSetupRestartAt = 0;

#include "AT_Interface.h"

void pokreniWiFiPortal();
void proveriBootDugme();
void objaviPairingAkoTreba();
void ukljuciRezimDodavanja();
bool obradiUsbProvisioning(); // USB povezivanje iz IoT Monitor desktop aplikacije



// =====================================================
// TIMEOUT
// =====================================================

const unsigned long WIFI_TIMEOUT_MS = 10000;
const unsigned long MQTT_TIMEOUT_MS = 10000;


// =====================================================
// KONFIGURACIONI MENI
// =====================================================

const unsigned long CONFIG_WAIT_MS = 5000;


// =====================================================
// SHT31 / I2C
// =====================================================

const int SDA_PIN = 21;
const int SCL_PIN = 22;


// =====================================================
// BOOT TASTER
// =====================================================

const int BTN_PIN = 0;
const unsigned long BOOT_HOLD_MS = 5000;
const unsigned long PAIRING_WINDOW_MS = 300000; // 5 min posle Wi-Fi setup-a
bool pairingAktivan = false;
unsigned long pairingPocetak = 0;
unsigned long pairingPoslednjeSlanje = 0;


// =====================================================
// SLANJE PODATAKA
// =====================================================

unsigned long poslednjeSlanje = 0;


// =====================================================
// MQTT TOPIC FUNKCIJE
// =====================================================

String topicData() {

  return "diplomski/" + nodeId + "/data";
}


String topicInfo() {

  return "diplomski/" + nodeId + "/info";
}


String topicStatus() {

  return "diplomski/" + nodeId + "/status";
}


String topicCommand() {

  return "diplomski/" + nodeId + "/command";
}

String topicResponse() {

  return "diplomski/" + nodeId + "/response";
}


// =====================================================
// JSON POMOCNE FUNKCIJE I INFO PORUKA
// =====================================================

bool jsonHasKey(const String& json, const char* key) {
  String marker = "\"" + String(key) + "\":";
  return json.indexOf(marker) >= 0;
}

String jsonGetValue(const String& json, const char* key) {
  String marker = "\"" + String(key) + "\":";
  int pos = json.indexOf(marker);

  if (pos < 0) {
    return "";
  }

  pos += marker.length();
  while (pos < json.length() && isWhitespace(json[pos])) {
    pos++;
  }

  if (pos >= json.length()) {
    return "";
  }

  // String vrednost, uz obradu osnovnih JSON escape sekvenci
  if (json[pos] == '"') {
    pos++;
    String value = "";
    bool escaped = false;

    for (int i = pos; i < json.length(); i++) {
      char ch = json[i];

      if (escaped) {
        if (ch == 'n') value += '\n';
        else if (ch == 'r') value += '\r';
        else if (ch == 't') value += '\t';
        else value += ch;
        escaped = false;
      }
      else if (ch == '\\') {
        escaped = true;
      }
      else if (ch == '"') {
        break;
      }
      else {
        value += ch;
      }
    }

    return value;
  }

  // Broj ili boolean vrednost
  int kraj = json.indexOf(',', pos);
  int krajObjekta = json.indexOf('}', pos);

  if (kraj < 0 || (krajObjekta >= 0 && krajObjekta < kraj)) {
    kraj = krajObjekta;
  }

  if (kraj < 0) {
    kraj = json.length();
  }

  String value = json.substring(pos, kraj);
  value.trim();
  return value;
}

String escapeJson(const String& input) {
  String output = "";

  for (unsigned int i = 0; i < input.length(); i++) {
    char ch = input[i];
    if (ch == '"' || ch == '\\') {
      output += '\\';
      output += ch;
    }
    else if (ch == '\n') output += "\\n";
    else if (ch == '\r') output += "\\r";
    else if (ch == '\t') output += "\\t";
    else output += ch;
  }

  return output;
}

bool validNodeId(const String& value) {
  if (value.length() == 0 || value.length() > 32) {
    return false;
  }

  for (unsigned int i = 0; i < value.length(); i++) {
    char ch = value[i];
    if (!(isAlphaNumeric(ch) || ch == '_' || ch == '-')) {
      return false;
    }
  }

  return true;
}

bool validIPv4(const String& value) {
  IPAddress testIP;
  return testIP.fromString(value);
}

// =====================================================
// USB Wi-Fi provisioning: lokalni serijski protokol za desktop aplikaciju.
// Ne menja Preferences sve dok se ne potvrdi uspešna Wi-Fi veza.
// Lozinka se ne ispisuje preko Serial-a.
// =====================================================
bool obradiUsbProvisioning() {
  if (!Serial.available() || Serial.peek() != '{') return false;
  String linija = Serial.readStringUntil('\n');
  linija.trim();
  if (linija.length() > 450 || jsonGetValue(linija, "cmd") != "iot_provision_v1") {
    return false;
  }
  String noviSsid = jsonGetValue(linija, "ssid");
  String novaLozinka = jsonGetValue(linija, "password");
  if (!jsonHasKey(linija, "ssid") || !jsonHasKey(linija, "password") ||
      noviSsid.length() == 0 || noviSsid.length() > 32 ||
      novaLozinka.length() > 63 ||
      (novaLozinka.length() > 0 && novaLozinka.length() < 8)) {
    Serial.println("IOT_SETUP_RESULT:{\"ok\":false,\"error\":\"invalid_wifi\"}");
    return true;
  }
  Serial.println("IOT_SETUP_PROGRESS:connecting");
  WiFi.mode(WIFI_AP_STA);
  WiFi.disconnect(false);
  WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
  WiFi.begin(noviSsid.c_str(), novaLozinka.c_str());
  unsigned long started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < WIFI_SETUP_TEST_TIMEOUT_MS) {
    delay(150);
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("IOT_SETUP_RESULT:{\"ok\":false,\"error\":\"wifi_unavailable\"}");
    Serial.flush();
    delay(750);
    // Vrati poslednja ispravna podešavanja; kod novog uređaja opet se otvara portal.
    ESP.restart();
    return true;
  }
  preferences.putString("ssid", noviSsid);
  preferences.putString("pass", novaLozinka);
  preferences.putBool("dhcp", true);
  preferences.putBool("pairPending", true);
  // Tehnički Node ID ostaje jedinstven. Korisnik bira prikazni naziv u aplikaciji.
  Serial.print("IOT_SETUP_RESULT:{\"ok\":true,\"id\":\"");
  Serial.print(escapeJson(nodeId));
  Serial.print("\",\"hwid\":\"");
  Serial.print(fizickiId());
  Serial.print("\",\"ip\":\"");
  Serial.print(WiFi.localIP().toString());
  Serial.println("\"}");
  Serial.flush();
  delay(1300);
  ESP.restart();
  return true;
}

// =====================================================
// WIFI SETUP PORTAL (ESP32 SoftAP + DNS captive portal)
// =====================================================

String jedinstveniSufiks() {
  uint32_t deo = (uint32_t)(ESP.getEfuseMac() & 0xFFFFFFULL);
  char buf[7];
  snprintf(buf, sizeof(buf), "%06lX", (unsigned long)deo);
  return String(buf);
}

// Isti fizicki identitet, nezavisan od korisnickog naziva i MQTT Node ID-ja.
String fizickiId() {
  uint64_t mac = ESP.getEfuseMac();
  char buf[13];
  snprintf(buf, sizeof(buf), "%012llX", (unsigned long long)mac);
  return String(buf);
}

// Dugme BOOT reaguje samo TOKOM RADA. Kratak pritisak nema funkciju.
// Ako je BOOT drzan pri resetovanju, cekamo da bude pusten: nema brisanja NVS.
void proveriBootDugme() {
  static bool dugmePustenoOdStarta = false;
  static unsigned long odKadPritisnuto = 0;
  static bool aktivirano = false;
  bool pritisnuto = digitalRead(BTN_PIN) == LOW;
  if (!dugmePustenoOdStarta) {
    if (!pritisnuto) dugmePustenoOdStarta = true;
    return;
  }
  if (!pritisnuto) {
    odKadPritisnuto = 0;
    aktivirano = false;
    return;
  }
  if (odKadPritisnuto == 0) odKadPritisnuto = millis();
  if (!aktivirano && millis() - odKadPritisnuto >= BOOT_HOLD_MS) {
    aktivirano = true;
    Serial.println("BOOT drzanje 5 s: otvaram Wi-Fi Setup (bez brisanja podesavanja).");
    if (mqtt.connected()) mqtt.disconnect();
    pokreniWiFiPortal(); // ponovnu konfiguraciju/registraciju korisnik bira telefonom
  }
}

// Dodavanje je eksplicitno: samo novokonfigurisani / ponovo upareni uredjaj
// najavljuje pairing na posebnoj temi. DATA sam po sebi NIJE registracija.
void ukljuciRezimDodavanja() {
  pairingAktivan = true;
  pairingPocetak = millis();
  pairingPoslednjeSlanje = 0;
  preferences.putBool("pairPending", false);
}

void objaviPairingAkoTreba() {
  if (!pairingAktivan || !mqtt.connected()) return;
  if (millis() - pairingPocetak >= PAIRING_WINDOW_MS) {
    pairingAktivan = false;
    return;
  }
  if (pairingPoslednjeSlanje != 0 && millis() - pairingPoslednjeSlanje < 4000) return;
  pairingPoslednjeSlanje = millis();
  String tema = "diplomski/" + nodeId + "/pair";
  String poruka = "{\"id\":\"" + escapeJson(nodeId) +
    "\",\"hwid\":\"" + fizickiId() +
    "\",\"mode\":\"pairing\",\"ip\":\"" +
    WiFi.localIP().toString() + "\"}";
  mqtt.publish(tema.c_str(), poruka.c_str(), false);
}

String htmlEscape(const String &s) {
  String rezultat;
  rezultat.reserve(s.length() + 16);
  for (size_t i = 0; i < s.length(); ++i) {
    switch (s[i]) {
      case '&': rezultat += "&amp;"; break;
      case '<': rezultat += "&lt;"; break;
      case '>': rezultat += "&gt;"; break;
      case '"': rezultat += "&quot;"; break;
      case '\'': rezultat += "&#39;"; break;
      default: rezultat += s[i]; break;
    }
  }
  return rezultat;
}

String wifiPortalStranica() {
  String str = R"PORTAL(<!doctype html><html lang="sr"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>IoT Monitor - Wi-Fi povezivanje</title>
<style>
*{box-sizing:border-box}body{margin:0;min-height:100vh;background:#0b1020;color:#ecf3ff;
font-family:Arial,sans-serif;display:flex;align-items:center;justify-content:center;padding:18px}
main{width:100%;max-width:420px;background:#151d30;border:1px solid #28344b;border-radius:18px;padding:26px}
h1{margin:0 0 8px;font-size:25px}p{color:#a8b9d0;line-height:1.55}
label{display:block;margin-top:18px;margin-bottom:7px;font-size:14px}
input{display:block;width:100%;padding:13px;border-radius:9px;border:1px solid #465774;
background:#0b1020;color:white;font-size:16px}
button{width:100%;padding:14px;border:0;border-radius:9px;background:#65a9ff;
color:#091321;font-size:16px;font-weight:bold;margin-top:24px}
small{color:#93a4bc;display:block;margin-top:16px;line-height:1.5}
#state{margin-top:18px;color:#f9c748;min-height:28px;overflow-wrap:anywhere}
</style></head><body><main><h1>IoT Monitor</h1>
<p>Poveži senzor sa kućnom Wi-Fi mrežom (2.4 GHz).</p>
<form action="/save" method="POST">
<label for="ssid">Naziv Wi-Fi mreže (SSID)</label>
<input id="ssid" name="ssid" maxlength="32" required autocomplete="off" placeholder="npr. MojWiFi">
<label for="password">Wi-Fi lozinka</label>
<input id="password" name="password" type="password" maxlength="63" placeholder="Lozinka mreže">
<input id="node" type="hidden" name="node" maxlength="32" value=")PORTAL";
  str += htmlEscape(nodeId);
  str += R"PORTAL(" required pattern="[a-zA-Z0-9_-]+">
<button type="submit">Poveži senzor</button></form>
)PORTAL";
  if (ssid.length()) {
    str += R"PORTAL(<form action="/pair" method="POST">
<button style="background:#263c59;color:white;margin-top:12px" type="submit">Ponovo dodaj bez promene Wi-Fi mreže</button>
</form>)PORTAL";
  }
  str += R"PORTAL(
<div id="state"></div><small>Senzor će proveriti mrežu pre čuvanja lozinke.
Ako povezivanje ne uspe, ostaje dostupna ova podešavajuća mreža.
Wi-Fi lozinka se ne prikazuje niti šalje IoT Monitor aplikaciji.</small>
<script>
async function refresh(){try{const r=await fetch('/status',{cache:'no-store'});
const j=await r.json();document.getElementById('state').textContent=j.message;
if(j.state==='success'){document.querySelector('button').disabled=true;}}
catch(e){}}
refresh();setInterval(refresh,1500);
</script></main></body></html>)PORTAL";
  return str;
}

void wifiPortalPrikazi() {
  wifiSetupWeb.sendHeader("Cache-Control", "no-store");
  wifiSetupWeb.send(200, "text/html; charset=utf-8", wifiPortalStranica());
}

void wifiPortalStatus() {
  wifiSetupWeb.sendHeader("Cache-Control", "no-store");
  String odgovor = "{\"state\":\"" + escapeJson(wifiSetupState) +
       "\",\"message\":\"" + escapeJson(wifiSetupStatus) + "\"}";
  wifiSetupWeb.send(200, "application/json; charset=utf-8", odgovor);
}

void wifiPortalPonovoDodaj() {
  if (ssid.length() == 0) {
    wifiSetupWeb.send(400, "text/plain", "Wi-Fi jos nije podesen.");
    return;
  }
  // Samo ko je fizicki aktivirao BOOT Setup AP moze ponovo otvoriti uparivanje.
  preferences.putBool("pairPending", true);
  wifiSetupWeb.send(200, "text/html; charset=utf-8",
    "<html><body><h2>Uparivanje aktivirano.</h2>"
    "<p>Vrati se u IoT Monitor na racunaru i klikni + Dodaj senzor.</p>"
    "<p>ESP32 se restartuje na prethodni Wi-Fi.</p></body></html>");
  delay(1000);
  ESP.restart();
}

void wifiPortalSacuvaj() {
  if (wifiSetupTesting || wifiSetupState == "testing" || wifiSetupRebooting) {
    wifiSetupWeb.send(409, "text/plain; charset=utf-8", "Sačekaj završetak postojeće provere.");
    return;
  }
  String noviSsid = wifiSetupWeb.arg("ssid");
  String novaLozinka = wifiSetupWeb.arg("password");
  String noviNode = nodeId;  // korisnik bira samo prikazni naziv u desktop app-u
  noviSsid.trim();
  noviNode.trim();
  if (noviSsid.length() < 1 || noviSsid.length() > 32 ||
      novaLozinka.length() > 63 ||
      (novaLozinka.length() > 0 && novaLozinka.length() < 8) ||
      !validNodeId(noviNode)) {
    wifiSetupWeb.send(400, "text/plain; charset=utf-8",
      "Neispravan SSID, lozinka (0 ili 8-63 znaka) ili naziv senzora.");
    return;
  }

  wifiPendingSsid = noviSsid;
  wifiPendingPass = novaLozinka;
  wifiPendingNode = noviNode;
  wifiSetupTesting = true;
  wifiSetupState = "testing";
  wifiSetupStatus = "Proveravam vezu na kućni Wi-Fi. Sačekaj do 15 sekundi...";
  wifiSetupWeb.sendHeader("Location", "/", true);
  wifiSetupWeb.send(303, "text/plain", "Proveravam...");
}

void pokreniWiFiPortal() {
  wifiSetupSuffix = jedinstveniSufiks();
  wifiSetupNetwork = "IoTMonitor-Setup-" + wifiSetupSuffix;
  wifiSetupState = "ready";
  wifiSetupStatus = "Unesi podatke kućnog Wi-Fi-ja.";
  wifiSetupTesting = false;
  wifiSetupRebooting = false;

  // AP+STA: ostavljamo mrezu portala dostupnom dok testiramo novi Wi-Fi.
  WiFi.disconnect(false);
  WiFi.mode(WIFI_AP_STA);
  // Ne koristiti sacuvanu staticku IP pri konfigurisanju nove mreze.
  WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
  IPAddress apIP(192, 168, 4, 1);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  if (!WiFi.softAP(wifiSetupNetwork.c_str(), WIFI_SETUP_AP_PASSWORD)) {
    Serial.println("Wi-Fi portal: ne mogu da pokrenem pristupnu tacku. Restart za 5 s.");
    delay(5000);
    ESP.restart();
  }

  wifiSetupDns.start(WIFI_SETUP_DNS_PORT, "*", apIP);
  wifiSetupWeb.on("/", HTTP_GET, wifiPortalPrikazi);
  wifiSetupWeb.on("/save", HTTP_POST, wifiPortalSacuvaj);
  wifiSetupWeb.on("/pair", HTTP_POST, wifiPortalPonovoDodaj);
  wifiSetupWeb.on("/status", HTTP_GET, wifiPortalStatus);
  wifiSetupWeb.onNotFound([]() {
    wifiSetupWeb.sendHeader("Location", "http://192.168.4.1/", true);
    wifiSetupWeb.send(302, "text/plain", "Otvori 192.168.4.1");
  });
  wifiSetupWeb.begin();

  Serial.println("======================================");
  Serial.println("WIFI SETUP PORTAL AKTIVAN");
  Serial.print("Mreza: "); Serial.println(wifiSetupNetwork);
  Serial.println("Lozinka za Setup AP: navedena u uputstvu za uredjaj");
  Serial.println("Otvori: http://192.168.4.1");
  Serial.println("======================================");

  while (true) {
    if (!atPoll()) obradiUsbProvisioning();
    wifiSetupDns.processNextRequest();
    wifiSetupWeb.handleClient();

    if (wifiSetupTesting) {
      wifiSetupTesting = false;
      WiFi.disconnect(false);
      WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
      WiFi.begin(wifiPendingSsid.c_str(), wifiPendingPass.c_str());
      wifiSetupTestStarted = millis();
      wifiSetupState = "testing";
      Serial.println("Wi-Fi portal: testiram novu mrezu (bez menjanja Preferences).");
    }

    if (wifiSetupState == "testing") {
      if (WiFi.status() == WL_CONNECTED) {
        // Tek sada nova Wi-Fi podesavanja postaju trajna.
        preferences.putString("ssid", wifiPendingSsid);
        preferences.putString("pass", wifiPendingPass);
        preferences.putString("nodeId", wifiPendingNode);
        preferences.putBool("dhcp", true);
        preferences.putBool("pairPending", true);
        // Broker ostaje kao ranije: discovery je primaran, IP samo fallback.
        ssid = wifiPendingSsid;
        password = wifiPendingPass;
        nodeId = wifiPendingNode;
        dhcpEnabled = true;
        wifiSetupState = "success";
        wifiSetupStatus = "Wi-Fi povezan! Senzor će se restartovati i pronaći IoT Monitor.";
        wifiSetupRestartAt = millis();
        wifiSetupRebooting = true;
        Serial.print("Wi-Fi portal: povezano; DHCP IP: ");
        Serial.println(WiFi.localIP());
      } else if (millis() - wifiSetupTestStarted > WIFI_SETUP_TEST_TIMEOUT_MS) {
        WiFi.disconnect(false);
        wifiSetupState = "failed";
        wifiSetupStatus = "Povezivanje nije uspelo. Proveri naziv i lozinku, pa pokušaj ponovo.";
        Serial.println("Wi-Fi portal: proba neuspesna. Stara konfiguracija je sacuvana.");
      }
    }

    if (wifiSetupRebooting &&
        millis() - wifiSetupRestartAt >= WIFI_SETUP_RESTART_DELAY_MS) {
      wifiSetupWeb.stop();
      wifiSetupDns.stop();
      ESP.restart();
    }
    delay(10);
  }
}

void objaviInfo() {
  String info = "{\"hwid\":\"" + fizickiId() + "\",\"id\":\"" + escapeJson(nodeId) +
    "\",\"ip\":\"" + escapeJson(WiFi.localIP().toString()) +
    "\",\"sensor\":\"SHT3-DIS\",\"device\":\"ESP32\",\"interval\":" +
    String(intervalSekundi) + ",\"sleep\":" + (sleepMode ? "true" : "false") +
    ",\"ssid\":\"" + escapeJson(ssid) +
    "\",\"dhcp\":" + String(dhcpEnabled ? "true" : "false") +
    ",\"broker\":\"" + escapeJson(brokerIp) +
    "\",\"broker_active\":\"" + escapeJson(aktivniBrokerIp) +
    "\",\"gateway\":\"" + escapeJson(WiFi.gatewayIP().toString()) +
    "\",\"subnet\":\"" + escapeJson(WiFi.subnetMask().toString()) +
    "\",\"dns\":\"" + escapeJson(WiFi.dnsIP().toString()) + "\"}";

  String infoTopic = topicInfo();
  mqtt.publish(infoTopic.c_str(), info.c_str(), true);
}


// =====================================================
// MQTT KOMANDE
// =====================================================

void obradiKomandu(
  char* topic,
  byte* payload,
  unsigned int length
) {

  String poruka = "";

  for (
    unsigned int i = 0;
    i < length;
    i++
  ) {

    poruka += (char)payload[i];
  }


  Serial.println();
  Serial.println("======================================");
  Serial.println("       MQTT KOMANDA PRIMLJENA");
  Serial.println("======================================");

  Serial.print(
    "Topic: "
  );

  Serial.println(
    topic
  );

  Serial.print("Poruka: ");
  // Wi-Fi lozinke se ne ispisuju u Serial Monitor.
  if (jsonHasKey(poruka, "pass")) Serial.println("[konfiguracija - lozinka sakrivena]");
  else Serial.println(poruka);


  // ===================================================
  // CELOKUPNA KONFIGURACIJA IZ DESKTOP APLIKACIJE
  // Komanda je retained da bi stigla i ako ESP32 spava.
  // Postavke se upisuju u Preferences, pa se ESP32 restartuje.
  // ===================================================

  if (poruka.startsWith("{\"command\":\"set_options\"")) {
    String noviSsid = jsonGetValue(poruka, "ssid");
    String noviBroker = jsonGetValue(poruka, "broker");
    String noviNodeId = jsonGetValue(poruka, "nodeId");
    String novaIP = jsonGetValue(poruka, "ipPlocice");
    String noviGateway = jsonGetValue(poruka, "gateway");
    String noviSubnet = jsonGetValue(poruka, "subnet");
    String noviDns = jsonGetValue(poruka, "dns");
    // Stara desktop aplikacija ne salje "dhcp": tada ne menjamo rezim.
    bool menjaDhcp = jsonHasKey(poruka, "dhcp");
    String noviDhcpText = jsonGetValue(poruka, "dhcp");
    bool noviDhcp = menjaDhcp ? (noviDhcpText == "true") : dhcpEnabled;
    String noviIntervalText = jsonGetValue(poruka, "interval");
    String noviSleepText = jsonGetValue(poruka, "sleepMode");

    bool validan = true;
    if (noviSsid.length() == 0 || noviSsid.length() > 32) validan = false;
    if (!validIPv4(noviBroker) || !validIPv4(novaIP) ||
        !validIPv4(noviGateway) || !validIPv4(noviSubnet) ||
        !validIPv4(noviDns)) validan = false;
    if (!validNodeId(noviNodeId)) validan = false;

    bool samoCifre = noviIntervalText.length() > 0;
    for (unsigned int i = 0; i < noviIntervalText.length(); i++) {
      if (!isDigit(noviIntervalText[i])) samoCifre = false;
    }
    unsigned long noviInterval = strtoul(noviIntervalText.c_str(), nullptr, 10);
    if (!samoCifre || noviInterval == 0) validan = false;
    if (noviSleepText != "true" && noviSleepText != "false") validan = false;
    if (menjaDhcp && noviDhcpText != "true" && noviDhcpText != "false") validan = false;

    bool menjaLozinku = jsonHasKey(poruka, "pass");
    String novaLozinka = jsonGetValue(poruka, "pass");
    if (menjaLozinku && novaLozinka.length() > 64) validan = false;

    String responseTopic = topicResponse();
    String commandTopic = topicCommand();

    if (!validan) {
      mqtt.publish(responseTopic.c_str(), "options_error:invalid_value", false);
      mqtt.publish(commandTopic.c_str(), "", true);
      Serial.println("Neispravna konfiguracija; podešavanja nisu primenjena.");
      return;
    }

    // Upisujemo PROBNU konfiguraciju, a ne radne vrednosti.
    // Ako Wi-Fi ili MQTT test padne, stare vrednosti ostaju netaknute.
    String zahtevId = jsonGetValue(poruka, "req");
    if (zahtevId.length() == 0 || zahtevId.length() > 36) {
      mqtt.publish(responseTopic.c_str(), "options_error:missing_request_id", false);
      mqtt.publish(commandTopic.c_str(), "", true);
      return;
    }
    preferences.putString("trialReq", zahtevId);
    preferences.putString("trialOldId", nodeId);
    preferences.putString("trialSsid", noviSsid);
    preferences.putString("trialPass", menjaLozinku ? novaLozinka : password);
    preferences.putString("trialBroker", noviBroker);
    preferences.putString("trialNode", noviNodeId);
    preferences.putString("trialIP", novaIP);
    preferences.putString("trialGw", noviGateway);
    preferences.putString("trialMask", noviSubnet);
    preferences.putString("trialDns", noviDns);
    preferences.putBool("trialDhcp", noviDhcp);
    preferences.putULong("trialInt", noviInterval);
    preferences.putBool("trialSleep", noviSleepText == "true");
    preferences.putBool("trialPending", true); // poslednji upis

    mqtt.publish(responseTopic.c_str(), "options_testing", false);
    // Retained zahtev vise nije potreban: probna konfiguracija je u flash-u.
    // Time sprecavamo ponovno primanje iste komande posle restartovanja.
    mqtt.publish(commandTopic.c_str(), "", true);
    restartRequested = true;
    return;
  }


  // ===================================================
  // FACTORY RESET IZ DESKTOP APLIKACIJE
  // ===================================================

  if (poruka.startsWith("{\"command\":\"factory_reset\"")) {
    String responseTopic = topicResponse();
    String commandTopic = topicCommand();
    preferences.clear();
    mqtt.publish(responseTopic.c_str(), "factory_reset_restarting", false);
    mqtt.publish(commandTopic.c_str(), "", true);
    restartRequested = true;
    return;
  }


  // ===================================================
  // PROMENA INTERVALA
  // ===================================================

  if (
    poruka.startsWith(
      "{\"command\":\"set_interval\""
    )
  ) {

    int valuePosition =
      poruka.indexOf(
        "\"value\":"
      );


    if (
      valuePosition < 0
    ) {

      Serial.println(
        "❌ Komanda nema value."
      );

      return;
    }


    String broj =
      poruka.substring(
        valuePosition + 8
      );


    int kraj =
      broj.indexOf(
        "}"
      );


    if (
      kraj >= 0
    ) {

      broj =
        broj.substring(
          0,
          kraj
        );
    }


    broj.trim();


    unsigned long noviInterval =
      strtoul(
        broj.c_str(),
        nullptr,
        10
      );


    if (
      noviInterval == 0
    ) {

      Serial.println(
        "❌ Interval mora biti veci od 0."
      );

      return;
    }


    // -------------------------------------------------
    // PROMENA INTERVALA
    // -------------------------------------------------

    intervalSekundi =
      noviInterval;


    // -------------------------------------------------
    // ČUVANJE U FLASH
    // -------------------------------------------------

    preferences.putULong(
      "interval",
      intervalSekundi
    );


    Serial.print(
      "✅ Novi interval: "
    );

    Serial.print(
      intervalSekundi
    );

    Serial.println(
      " sekundi."
    );


    // -------------------------------------------------
    // POTVRDA STATUSOM
    // -------------------------------------------------

    String responseTopic =
      topicResponse();


    String potvrda =
      "interval_changed:" +
      String(intervalSekundi);


    mqtt.publish(
      responseTopic.c_str(),
      potvrda.c_str(),
      false
    );

    // -------------------------------------------------
    // SLANJE NOVOG INFO
    // -------------------------------------------------

    objaviInfo();

    Serial.println(
      "✅ Nova konfiguracija poslata aplikaciji."
    );
  }
}


// =====================================================
// PROBNA WIFI/MQTT KONFIGURACIJA - BEZBEDAN POVRATAK
// =====================================================

// Ove funkcije su definisane kasnije u fajlu.
void ucitajPodesavanja();
bool spojiWiFi();
bool spojiMQTT();
void izaberiMQTTBroker();

// Poziva se vrlo rano u setup(), pre standardnog Wi-Fi povezivanja.
// U Preferences do ovog trenutka jos uvek stoje STARA ispravna podesavanja.
void obradiProbnuKonfiguraciju() {
  if (!preferences.getBool("trialPending", false)) return;

  Serial.println("PROBA nove Wi-Fi/MQTT konfiguracije (stara je sacuvana).");
  String zahtevId = preferences.getString("trialReq", "");
  String stariId = preferences.getString("trialOldId", nodeId);

  // Privremeno menjamo samo RAM, ne trajna podesavanja.
  ssid = preferences.getString("trialSsid", ssid);
  password = preferences.getString("trialPass", password);
  brokerIp = preferences.getString("trialBroker", brokerIp);
  nodeId = preferences.getString("trialNode", nodeId);
  staticIpStr = preferences.getString("trialIP", staticIpStr);
  gatewayStr = preferences.getString("trialGw", gatewayStr);
  subnetStr = preferences.getString("trialMask", subnetStr);
  dnsStr = preferences.getString("trialDns", dnsStr);
  dhcpEnabled = preferences.getBool("trialDhcp", dhcpEnabled);

  bool wifiOK = spojiWiFi();
  bool mqttOK = false;
  if (wifiOK) {
    // I probna konfiguracija koristi discovery kao redovni MQTT.
    izaberiMQTTBroker();
    mqtt.setBufferSize(1024);
    mqtt.setSocketTimeout(5);
    // Probni MQTT ID je razlicit od stalnog - nema konflikt sa node-om.
    String testKlijent = "test-" + nodeId;
    mqttOK = mqtt.connect(testKlijent.c_str());
    if (mqttOK) mqtt.disconnect();
  }

  String razlog = wifiOK ? "mqtt_failed" : "wifi_failed";
  if (wifiOK && mqttOK) {
    Serial.println("Proba uspela - cuvam novu konfiguraciju.");
    preferences.putString("ssid", ssid);
    preferences.putString("pass", password);
    preferences.putString("broker", brokerIp);
    preferences.putString("nodeId", nodeId);
    preferences.putString("ipPlocice", staticIpStr);
    preferences.putString("gateway", gatewayStr);
    preferences.putString("subnet", subnetStr);
    preferences.putString("dns", dnsStr);
    preferences.putBool("dhcp", dhcpEnabled);
    preferences.putULong("interval", preferences.getULong("trialInt", 5));
    preferences.putBool("sleepMode", preferences.getBool("trialSleep", false));
    razlog = "ok";
  } else {
    Serial.print("Proba neuspesna (");
    Serial.print(razlog);
    Serial.println(") - vracam prethodna podesavanja.");
  }

  // Rezultat se cuva do narednog uspesnog MQTT povezivanja.
  preferences.putString("resultReq", zahtevId);
  preferences.putString("resultOldId", stariId);
  preferences.putString("resultWhy", razlog);
  preferences.putBool("resultReady", true);
  preferences.putBool("trialPending", false);

  WiFi.disconnect(true);
  delay(300);
  ESP.restart();
}

void posaljiRezultatKonfiguracije() {
  if (!preferences.getBool("resultReady", false)) return;
  String odgovorTopic = "diplomski/" +
      preferences.getString("resultOldId", nodeId) + "/response";
  String razlog = preferences.getString("resultWhy", "unknown");
  String id = escapeJson(preferences.getString("resultReq", ""));
  String odgovor = "{\"event\":\"options_result\",\"req\":\"" + id +
      "\",\"ok\":" + String(razlog == "ok" ? "true" : "false") +
      ",\"error\":\"" + escapeJson(razlog == "ok" ? "" : razlog) + "\"}";
  if (mqtt.publish(odgovorTopic.c_str(), odgovor.c_str(), false)) {
    mqtt.loop();
    delay(250);
    preferences.putBool("resultReady", false);
    Serial.print("Potvrda konfiguracije: ");
    Serial.println(odgovor);
  }
}

// =====================================================
// SETUP
// =====================================================

void setup() {

  Serial.begin(115200);

  delay(1000);

  Wire.begin(
    SDA_PIN,
    SCL_PIN
  );

  pinMode(
    BTN_PIN,
    INPUT_PULLUP
  );


  // ===================================================
  // ISPIS STARTA
  // ===================================================

  Serial.println();
  Serial.println("======================================");
  Serial.println("       DIPLOMSKI - ESP32 NODE");
  Serial.println("======================================");


  // ===================================================
  // RAZLOG BUĐENJA
  // ===================================================

  esp_sleep_wakeup_cause_t razlog =
    esp_sleep_get_wakeup_cause();


  if (
    razlog == ESP_SLEEP_WAKEUP_TIMER
  ) {

    Serial.println(
      "Buđenje iz DEEP SLEEP-a."
    );

  }
  else {

    Serial.println(
      "Normalno pokretanje."
    );
  }


  // ===================================================
  // SHT31
  // ===================================================

  if (
    !sht31.begin(0x44)
  ) {

    Serial.println(
      "❌ SHT3-DIS nije pronađen!"
    );

  }
  else {

    Serial.println(
      "✅ SHT3-DIS pronađen."
    );
  }


  // ===================================================
  // FLASH
  // ===================================================

  preferences.begin(
    "diplomski",
    false
  );


  // BOOT vise nikad ne brise Preferences pri paljenju/resetovanju.
  // Fabrički reset ostaje moguc iz potvrđene aplikacijske opcije.

  // ===================================================
  // UČITAVANJE PODEŠAVANJA
  // ===================================================

  ucitajPodesavanja();

  // Kod neuspesne provere stare Preferences vrednosti ostaju sacuvane.
  obradiProbnuKonfiguraciju();


  // ===================================================
  // PRVO POKRETANJE: TELEFON UMESTO SERIAL MONITORA
  // ===================================================

  if (ssid.length() == 0) {
    Serial.println("Wi-Fi nije podesen - pokrecem Wi-Fi portal.");
    pokreniWiFiPortal();  // nakon validne konfiguracije radi ESP.restart()
  }

  // Prazan brokerIp je DOZVOLJEN: broker ce biti pronadjen preko UDP-a.


  // ===================================================
  // OPCIONI MENI
  // ===================================================

  provjeriKonfiguracioniMeni();


  // ===================================================
  // SLEEP MODE
  // ===================================================

  if (
    sleepMode
  ) {

    Serial.println();
    Serial.println(
      "REŽIM: DEEP SLEEP"
    );

    Serial.print(
      "Interval: "
    );

    Serial.print(
      intervalSekundi
    );

    Serial.println(
      " sekundi"
    );

  }
  else {

    Serial.println();
    Serial.println(
      "REŽIM: NORMALNI RAD"
    );

    Serial.print(
      "Interval: "
    );

    Serial.print(
      intervalSekundi
    );

    Serial.println(
      " sekundi"
    );
  }


  // ===================================================
  // WIFI
  // ===================================================

  // Dva pokusaja sa sacuvanim Wi-Fi podacima; potom portal.
  // Time nije potreban Serial Monitor ako se uredjaj preseli kod klijenta.
  if (!spojiWiFi()) {
    delay(WIFI_RETRY_PAUSE_MS);
    if (!spojiWiFi()) {
      Serial.println("Wi-Fi nije dostupan. Otvaram setup portal.");
      pokreniWiFiPortal();
    }
  }


  // ===================================================
  // MQTT SERVER
  // ===================================================

  mqtt.setServer(
    brokerIp.c_str(),
    BROKER_PORT
  );

  // Veći MQTT paket potreban je za kompletnu JSON konfiguraciju.
  mqtt.setBufferSize(1024);


  // ===================================================
  // MQTT CALLBACK
  // ===================================================

  mqtt.setCallback(
    obradiKomandu
  );


  // ===================================================
  // MQTT
  // ===================================================

  // Nema blokiranja na Serial Monitoru dok PC IoT Monitor nije upaljen.
  while (!spojiMQTT()) {
    proveriBootDugme();
    if (!atPoll()) obradiUsbProvisioning();
    Serial.println("IoT Monitor/MQTT jos nije dostupan. Pokusavam ponovo...");
    if (WiFi.status() != WL_CONNECTED) {
      if (!spojiWiFi()) {
        delay(WIFI_RETRY_PAUSE_MS);
        if (!spojiWiFi()) pokreniWiFiPortal();
      }
    }
    delay(3000);
  }


  // ===================================================
  // KRATAK PROZOR ZA RETAINED MQTT KOMANDE
  // Bitno kada je ESP32 bio u DEEP SLEEP-u i treba da primi
  // novu konfiguraciju, uključujući Sleep OFF.
  // ===================================================

  unsigned long commandWindowStart = millis();
  while (millis() - commandWindowStart < 1200) {
    atPoll();
    mqtt.loop();

    if (restartRequested) {
      delay(250);
      ESP.restart();
    }

    delay(10);
  }


  // USB ili telefonski portal su otvorili eksplicitni period uparivanja.
  if (preferences.getBool("pairPending", false)) ukljuciRezimDodavanja();
  objaviPairingAkoTreba();

  // Potvrda uspesne probe ili povratka na prethodnu konfiguraciju.
  posaljiRezultatKonfiguracije();

  // ===================================================
  // SLEEP MODE
  // ===================================================

  if (
    sleepMode
  ) {
    // Posle novog uparivanja, ostavi prozor od 30 s da desktop primi signal
    // i kada je inače uključen Deep Sleep. (U sleep-u dugme ne reaguje.)
    if (pairingAktivan) {
      unsigned long od = millis();
      while (millis() - od < 30000UL) {
        mqtt.loop();
        objaviPairingAkoTreba();
        delay(80);
      }
    }
    izvrsiMerenjeISlanje();

    idiUSleep();
  }
}


// =====================================================
// LOOP
// =====================================================

void loop() {
  proveriBootDugme();
  bool atBusy = atPoll();
  if (!atBusy) obradiUsbProvisioning();

  // ---------------------------------------------------
  // Ako je sleep mode uključen
  // ---------------------------------------------------

  if (
    sleepMode
  ) {

    delay(1000);

    return;
  }


  // ===================================================
  // WIFI
  // ===================================================

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi izgubljen. Pokusavam reconnect...");
    if (!spojiWiFi()) {
      delay(WIFI_RETRY_PAUSE_MS);
      if (!spojiWiFi()) pokreniWiFiPortal();
    }
  }


  // ===================================================
  // MQTT
  // ===================================================

  if (
    !mqtt.connected()
  ) {

    if (!spojiMQTT()) {
      Serial.println("MQTT broker nije dostupan; ponavljam bez Serial Monitora.");
      delay(3000);
      return;
    }
  }


  // ===================================================
  // MQTT OBRADA
  // ===================================================

  mqtt.loop();
  objaviPairingAkoTreba();

  if (restartRequested) {
    delay(250);
    ESP.restart();
  }


  // ===================================================
  // KONFIGURACIONI MENI TOKOM RADA
  // ===================================================

  if (
    !atBusy && Serial.available() > 0
  ) {

    char znak =
      Serial.peek();


    if (
      znak == 'c' ||
      znak == 'C'
    ) {

      Serial.read();


      while (
        Serial.available() > 0
      ) {

        Serial.read();
      }


      konfiguracioniMeni();


      Serial.println();
      Serial.println(
        "Konfiguracija završena."
      );

      Serial.println(
        "Restartujem..."
      );


      delay(1000);

      ESP.restart();
    }
  }


  // ===================================================
  // NORMALNI RAD
  // ===================================================

  unsigned long intervalMs =
    intervalSekundi * 1000UL;


  if (
    millis() - poslednjeSlanje >=
    intervalMs
  ) {

    poslednjeSlanje =
      millis();


    izvrsiMerenjeISlanje();
  }
}


// =====================================================
// UČITAVANJE PODEŠAVANJA
// =====================================================

void ucitajPodesavanja() {

  ssid =
    preferences.getString(
      "ssid",
      ""
    );


  password =
    preferences.getString(
      "pass",
      ""
    );


  brokerIp =
    preferences.getString(
      "broker",
      ""
    );


  nodeId =
    preferences.getString(
      "nodeId",
      "node1"
    );

  // Svaka nova, jos nekonfigurisana plocica dobija svoj jedinstven ID.
  // Postojeci node1/node2 i njihove Preferences ostaju netaknuti.
  if (ssid.length() == 0 && !preferences.isKey("nodeId")) {
    nodeId = "node-" + fizickiId();
    preferences.putString("nodeId", nodeId);
  }


  staticIpStr =
    preferences.getString(
      "ipPlocice",
      "192.168.0.201"
    );

  // Novi uredjaj bez sacuvane staticke IP pocinje sa DHCP-om.
  // Postojeci node1/node2 ostaju na statici dok korisnik ne odabere DHCP.
  dhcpEnabled = preferences.getBool("dhcp", !preferences.isKey("ipPlocice"));


  gatewayStr =
    preferences.getString(
      "gateway",
      "192.168.0.1"
    );


  subnetStr =
    preferences.getString(
      "subnet",
      "255.255.255.0"
    );


  dnsStr =
    preferences.getString(
      "dns",
      "192.168.0.1"
    );


  intervalSekundi =
    preferences.getULong(
      "interval",
      5
    );


  sleepMode =
    preferences.getBool(
      "sleepMode",
      false
    );


  if (
    intervalSekundi == 0
  ) {

    intervalSekundi = 1;
  }
}


// =====================================================
// KONFIGURACIONI MENI PRI STARTU
// =====================================================

void provjeriKonfiguracioniMeni() {

  Serial.println();
  Serial.println("======================================");
  Serial.println("       PLOCICA SE POKRECE");
  Serial.println("======================================");

  Serial.println(
    "Pritisni 'c' + ENTER u narednih 5 sekundi"
  );

  Serial.println(
    "za konfiguracioni meni."
  );

  Serial.println();


  unsigned long pocetak =
    millis();


  while (
    millis() - pocetak <
    CONFIG_WAIT_MS
  ) {

    if (
      Serial.available() > 0
    ) {
      if (atPoll()) { delay(1); continue; }
      if (Serial.peek() == '{') {
        obradiUsbProvisioning();
        continue;
      }
      char znak =
        Serial.read();


      if (
        znak == 'c' ||
        znak == 'C'
      ) {

        while (
          Serial.available() > 0
        ) {

          Serial.read();
        }


        konfiguracioniMeni();


        Serial.println();
        Serial.println(
          "Konfiguracija završena."
        );

        Serial.println(
          "Restartujem..."
        );


        delay(1000);

        ESP.restart();
      }
    }


    delay(10);
  }
}


// =====================================================
// KONFIGURACIONI MENI
// =====================================================

void konfiguracioniMeni() {

  while (true) {

    Serial.println();
    Serial.println("======================================");
    Serial.println("        KONFIGURACIONI MENI");
    Serial.println("======================================");

    Serial.println(
      "1  - WiFi SSID"
    );

    Serial.println(
      "2  - WiFi lozinka"
    );

    Serial.println(
      "3  - MQTT Broker IP"
    );

    Serial.println(
      "4  - Node ID"
    );

    Serial.println(
      "5  - Staticka IP adresa plocice"
    );

    Serial.println(
      "6  - Gateway"
    );

    Serial.println(
      "7  - Subnet"
    );

    Serial.println(
      "8  - DNS"
    );

    Serial.println(
      "9  - Interval ocitavanja"
    );

    Serial.println(
      "10 - Sleep mode ON/OFF"
    );

    Serial.println(
      "11 - Prikazi trenutna podesavanja"
    );

    Serial.println(
      "12 - IP rezim (DHCP / STATICKA)"
    );

    Serial.println("13 - Pokreni Wi-Fi Setup Portal (telefon)");

    Serial.println(
      "R  - Factory Reset"
    );

    Serial.println(
      "0  - Izlaz"
    );

    Serial.println();

    Serial.print(
      "Izaberi opciju: "
    );


    String izbor =
      procitajSerial();


    // =================================================
    // 1 - SSID
    // =================================================

    if (
      izbor == "1"
    ) {

      Serial.println();

      Serial.print(
        "Trenutni SSID: "
      );

      Serial.println(
        ssid
      );

      Serial.print(
        "Novi SSID: "
      );


      ssid =
        procitajSerial();


      preferences.putString(
        "ssid",
        ssid
      );


      Serial.println(
        "✅ SSID sacuvan."
      );
    }


    // =================================================
    // 2 - LOZINKA
    // =================================================

    else if (
      izbor == "2"
    ) {

      Serial.println();

      Serial.println(
        "Trenutna lozinka se ne prikazuje."
      );

      Serial.print(
        "Nova lozinka: "
      );


      password =
        procitajSerial();


      preferences.putString(
        "pass",
        password
      );


      Serial.println(
        "✅ Lozinka sacuvana."
      );
    }


    // =================================================
    // 3 - BROKER
    // =================================================

    else if (
      izbor == "3"
    ) {

      Serial.println();

      Serial.print(
        "Trenutna Broker IP: "
      );

      Serial.println(
        brokerIp
      );

      Serial.print(
        "Nova Broker IP: "
      );


      String novaIP =
        procitajSerial();


      IPAddress testIP;


      if (
        testIP.fromString(
          novaIP
        )
      ) {

        brokerIp =
          novaIP;


        preferences.putString(
          "broker",
          brokerIp
        );


        Serial.println(
          "✅ Broker IP sacuvan."
        );

      }
      else {

        Serial.println(
          "❌ Neispravna IP adresa!"
        );
      }
    }


    // =================================================
    // 4 - NODE ID
    // =================================================

    else if (
      izbor == "4"
    ) {

      Serial.println();

      Serial.print(
        "Trenutni Node ID: "
      );

      Serial.println(
        nodeId
      );

      Serial.print(
        "Novi Node ID: "
      );


      String noviId =
        procitajSerial();


      if (
        noviId.length() > 0
      ) {

        nodeId =
          noviId;


        preferences.putString(
          "nodeId",
          nodeId
        );


        Serial.println(
          "✅ Node ID sacuvan."
        );

      }
      else {

        Serial.println(
          "❌ Node ID ne moze biti prazan."
        );
      }
    }


    // =================================================
    // 5 - IP PLOČICE
    // =================================================

    else if (
      izbor == "5"
    ) {

      Serial.println();

      Serial.print(
        "Trenutna IP plocice: "
      );

      Serial.println(
        staticIpStr
      );

      Serial.print(
        "Nova staticka IP plocice: "
      );


      String novaIP =
        procitajSerial();


      IPAddress testIP;


      if (
        testIP.fromString(
          novaIP
        )
      ) {

        staticIpStr =
          novaIP;


        preferences.putString(
          "ipPlocice",
          staticIpStr
        );
        // Eksplicitan unos staticke IP automatski prebacuje u STATIC rezim.
        dhcpEnabled = false;
        preferences.putBool("dhcp", false);

        Serial.println(
          "✅ Staticka IP sacuvana. DHCP iskljucen."
        );

      }
      else {

        Serial.println(
          "❌ Neispravna IP adresa!"
        );
      }
    }


    // =================================================
    // 6 - GATEWAY
    // =================================================

    else if (
      izbor == "6"
    ) {

      Serial.println();

      Serial.print(
        "Trenutni Gateway: "
      );

      Serial.println(
        gatewayStr
      );

      Serial.print(
        "Novi Gateway: "
      );


      String novaIP =
        procitajSerial();


      IPAddress testIP;


      if (
        testIP.fromString(
          novaIP
        )
      ) {

        gatewayStr =
          novaIP;


        preferences.putString(
          "gateway",
          gatewayStr
        );


        Serial.println(
          "✅ Gateway sacuvan."
        );

      }
      else {

        Serial.println(
          "❌ Neispravna IP adresa!"
        );
      }
    }


    // =================================================
    // 7 - SUBNET
    // =================================================

    else if (
      izbor == "7"
    ) {

      Serial.println();

      Serial.print(
        "Trenutni Subnet: "
      );

      Serial.println(
        subnetStr
      );

      Serial.print(
        "Novi Subnet: "
      );


      String novaIP =
        procitajSerial();


      IPAddress testIP;


      if (
        testIP.fromString(
          novaIP
        )
      ) {

        subnetStr =
          novaIP;


        preferences.putString(
          "subnet",
          subnetStr
        );


        Serial.println(
          "✅ Subnet sacuvan."
        );

      }
      else {

        Serial.println(
          "❌ Neispravna IP adresa!"
        );
      }
    }


    // =================================================
    // 8 - DNS
    // =================================================

    else if (
      izbor == "8"
    ) {

      Serial.println();

      Serial.print(
        "Trenutni DNS: "
      );

      Serial.println(
        dnsStr
      );

      Serial.print(
        "Novi DNS: "
      );


      String novaIP =
        procitajSerial();


      IPAddress testIP;


      if (
        testIP.fromString(
          novaIP
        )
      ) {

        dnsStr =
          novaIP;


        preferences.putString(
          "dns",
          dnsStr
        );


        Serial.println(
          "✅ DNS sacuvan."
        );

      }
      else {

        Serial.println(
          "❌ Neispravna IP adresa!"
        );
      }
    }


    // =================================================
    // 9 - INTERVAL
    // =================================================

    else if (
      izbor == "9"
    ) {

      Serial.println();

      Serial.print(
        "Trenutni interval: "
      );

      Serial.print(
        intervalSekundi
      );

      Serial.println(
        " sekundi"
      );

      Serial.println();

      Serial.print(
        "Novi interval u sekundama: "
      );


      String unos =
        procitajSerial();


      bool validanBroj = true;


      for (
        unsigned int i = 0;
        i < unos.length();
        i++
      ) {

        if (
          !isDigit(
            unos[i]
          )
        ) {

          validanBroj = false;

          break;
        }
      }


      if (
        validanBroj &&
        unos.length() > 0
      ) {

        unsigned long noviInterval =
          strtoul(
            unos.c_str(),
            nullptr,
            10
          );


        if (
          noviInterval > 0
        ) {

          intervalSekundi =
            noviInterval;


          preferences.putULong(
            "interval",
            intervalSekundi
          );


          Serial.print(
            "✅ Novi interval: "
          );

          Serial.print(
            intervalSekundi
          );

          Serial.println(
            " sekundi."
          );

        }
        else {

          Serial.println(
            "❌ Interval mora biti veci od 0."
          );
        }

      }
      else {

        Serial.println(
          "❌ Unesi samo broj sekundi."
        );
      }
    }


    // =================================================
    // 10 - SLEEP MODE
    // =================================================

    else if (
      izbor == "10"
    ) {

      Serial.println();

      Serial.print(
        "Trenutni Sleep mode: "
      );


      if (
        sleepMode
      ) {

        Serial.println(
          "ON"
        );

      }
      else {

        Serial.println(
          "OFF"
        );
      }


      Serial.println();

      Serial.println(
        "1 - ON"
      );

      Serial.println(
        "0 - OFF"
      );

      Serial.print(
        "Izaberi: "
      );


      String sleepIzbor =
        procitajSerial();


      if (
        sleepIzbor == "1"
      ) {

        sleepMode =
          true;


        preferences.putBool(
          "sleepMode",
          true
        );


        Serial.println(
          "✅ Sleep mode ukljucen."
        );

      }
      else if (
        sleepIzbor == "0"
      ) {

        sleepMode =
          false;


        preferences.putBool(
          "sleepMode",
          false
        );


        Serial.println(
          "✅ Sleep mode iskljucen."
        );

      }
      else {

        Serial.println(
          "❌ Nepoznata opcija."
        );
      }
    }


    // =================================================
    // 11 - PRIKAZ
    // =================================================

    else if (
      izbor == "11"
    ) {

      ispisiPodesavanja();
    }


    // =================================================
    // 12 - DHCP / STATICKA IP
    // =================================================
    else if (izbor == "12") {
      Serial.println();
      Serial.print("Trenutni rezim: ");
      Serial.println(dhcpEnabled ? "DHCP" : "STATICKA IP");
      Serial.println("1 - DHCP (IP automatski od rutera)");
      Serial.println("0 - STATICKA IP (rucna podesavanja)");
      Serial.print("Izbor: ");
      String novaOpcija = procitajSerial();
      novaOpcija.trim();
      if (novaOpcija == "1" || novaOpcija == "0") {
        dhcpEnabled = (novaOpcija == "1");
        preferences.putBool("dhcp", dhcpEnabled);
        Serial.print("Sacuvan IP rezim: ");
        Serial.println(dhcpEnabled ? "DHCP" : "STATICKA IP");
        Serial.println("Novi rezim vazi nakon restarta.");
      } else {
        Serial.println("Neispravan izbor; podesavanje nije promenjeno.");
      }
    }


    else if (izbor == "13") {
      Serial.println("Rucno pokrecem Wi-Fi portal.");
      pokreniWiFiPortal();
    }

    // =================================================
    // FACTORY RESET
    // =================================================

    else if (
      izbor == "R" ||
      izbor == "r"
    ) {

      Serial.println();

      Serial.println(
        "⚠️ DA LI ZELIS FACTORY RESET?"
      );

      Serial.println(
        "Upisi DA za potvrdu:"
      );


      String potvrda =
        procitajSerial();


      if (
        potvrda == "DA" ||
        potvrda == "da"
      ) {

        preferences.clear();


        Serial.println(
          "✅ Sva podesavanja obrisana."
        );

        Serial.println(
          "Restartujem..."
        );


        delay(1500);

        ESP.restart();

      }
      else {

        Serial.println(
          "Factory Reset otkazan."
        );
      }
    }


    // =================================================
    // IZLAZ
    // =================================================

    else if (
      izbor == "0"
    ) {

      Serial.println(
        "Izlaz iz konfiguracionog menija."
      );

      break;
    }


    // =================================================
    // NEPOZNATA OPCIJA
    // =================================================

    else {

      Serial.println(
        "❌ Nepoznata opcija."
      );
    }
  }
}


// =====================================================
// PRIKAZ PODEŠAVANJA
// =====================================================

void ispisiPodesavanja() {

  Serial.println();
  Serial.println("======================================");
  Serial.println("       TRENUTNA PODESAVANJA");
  Serial.println("======================================");

  Serial.print(
    "WiFi SSID: "
  );

  Serial.println(
    ssid
  );


  Serial.print(
    "WiFi lozinka: "
  );

  Serial.println(
    "********"
  );


  Serial.print(
    "MQTT Broker IP: "
  );

  Serial.println(
    brokerIp
  );


  Serial.print(
    "MQTT Port: "
  );

  Serial.println(
    BROKER_PORT
  );


  Serial.print(
    "Node ID: "
  );

  Serial.println(
    nodeId
  );


  Serial.print("IP rezim: ");
  Serial.println(dhcpEnabled ? "DHCP" : "STATICKA IP");
  Serial.print("Sacuvana staticka IP (rezerva): ");
  Serial.println(staticIpStr);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Trenutna IP: ");
    Serial.println(WiFi.localIP());
  }


  Serial.print(
    "Gateway: "
  );

  Serial.println(
    gatewayStr
  );


  Serial.print(
    "Subnet: "
  );

  Serial.println(
    subnetStr
  );


  Serial.print(
    "DNS: "
  );

  Serial.println(
    dnsStr
  );


  Serial.print(
    "Interval: "
  );

  Serial.print(
    intervalSekundi
  );

  Serial.println(
    " s"
  );


  Serial.print(
    "Sleep mode: "
  );


  if (
    sleepMode
  ) {

    Serial.println(
      "ON"
    );

  }
  else {

    Serial.println(
      "OFF"
    );
  }


  Serial.println(
    "======================================"
  );
}


// =====================================================
// WIFI
// =====================================================

bool spojiWiFi() {

  WiFi.mode(WIFI_STA);

  if (dhcpEnabled) {
    Serial.println("IP rezim: DHCP (ruter dodeljuje adresu)");
    // VAZNO: eksplicitno vratiti DHCP, posto je prethodni poziv
    // WiFi.config() mozda podesio staticku adresu u istom radu.
    if (!WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE)) {
      Serial.println("Greska pri ukljucivanju DHCP-a.");
      return false;
    }
  } else {
    Serial.println("IP rezim: STATICKA IP");
    IPAddress localIP;
    IPAddress gateway;
    IPAddress subnet;
    IPAddress dns;
    if (!localIP.fromString(staticIpStr) ||
        !gateway.fromString(gatewayStr) ||
        !subnet.fromString(subnetStr) ||
        !dns.fromString(dnsStr)) {
      Serial.println("Neispravna staticka IP / gateway / subnet / DNS adresa.");
      return false;
    }
    if (!WiFi.config(localIP, gateway, subnet, dns)) {
      Serial.println("Greska pri WiFi.config() za staticku adresu.");
      return false;
    }
  }

  WiFi.disconnect();

  delay(100);


  WiFi.begin(
    ssid.c_str(),
    password.c_str()
  );


  Serial.println();

  Serial.print(
    "WiFi povezivanje na: "
  );

  Serial.println(
    ssid
  );


  unsigned long pocetak =
    millis();


  // ---------------------------------------------------
  // CEKANJE
  // ---------------------------------------------------

  while (
    WiFi.status() != WL_CONNECTED
  ) {

    delay(500);

    Serial.print(".");


    if (
      millis() - pocetak >=
      WIFI_TIMEOUT_MS
    ) {

      Serial.println();

      Serial.println(
        "❌ WiFi timeout."
      );

      WiFi.disconnect();

      return false;
    }
  }


  // ---------------------------------------------------
  // USPESNO
  // ---------------------------------------------------

  Serial.println();

  Serial.println(
    "✅ WiFi povezan."
  );


  Serial.print(
    "IP: "
  );

  Serial.println(
    WiFi.localIP()
  );
  Serial.print("Gateway (stvarni): ");
  Serial.println(WiFi.gatewayIP());
  Serial.print("Subnet (stvarni): ");
  Serial.println(WiFi.subnetMask());

  Serial.print(
    "RSSI: "
  );

  Serial.print(
    WiFi.RSSI()
  );

  Serial.println(
    " dBm"
  );


  return true;
}


// =====================================================
// AUTOMATSKO OTKRIVANJE MQTT BROKERA (UDP DISCOVERY)
// =====================================================

bool pronadjiBrokerNaMrezi(String &ipAdresa) {
  if (WiFi.status() != WL_CONNECTED) return false;

  // Koristi stvarnu subnet masku umesto fiksnog 255.255.255.255.
  IPAddress lokalna = WiFi.localIP();
  IPAddress maska = WiFi.subnetMask();
  IPAddress broadcast(
    lokalna[0] | (uint8_t)(~maska[0]),
    lokalna[1] | (uint8_t)(~maska[1]),
    lokalna[2] | (uint8_t)(~maska[2]),
    lokalna[3] | (uint8_t)(~maska[3])
  );

  WiFiUDP udp;
  if (!udp.begin(0)) {
    Serial.println("Discovery: UDP nije dostupan.");
    return false;
  }

  Serial.print("Discovery: trazim IoT Monitor na ");
  Serial.print(broadcast);
  Serial.print(":");
  Serial.println(DISCOVERY_PORT);

  if (!udp.beginPacket(broadcast, DISCOVERY_PORT)) {
    udp.stop();
    return false;
  }

  udp.write((const uint8_t*)DISCOVERY_REQUEST, strlen(DISCOVERY_REQUEST));
  if (!udp.endPacket()) {
    udp.stop();
    return false;
  }

  unsigned long pocetak = millis();
  while (millis() - pocetak < DISCOVERY_TIMEOUT_MS) {
    int duzina = udp.parsePacket();
    if (duzina > 0) {
      IPAddress posiljalac = udp.remoteIP();
      String odgovor;
      // Ogranicavamo velicinu odgovora koji citamo.
      while (udp.available() > 0 && odgovor.length() < 256) {
        odgovor += (char)udp.read();
      }
      while (udp.available() > 0) udp.read();

      // Server iz mqtt_discovery_server.py koristi ove oznake.
      // IP dobijamo iz stvarne adrese posiljaoca UDP paketa.
      if (odgovor.indexOf("\"service\"") >= 0 &&
          odgovor.indexOf("iot-monitor-mqtt") >= 0 &&
          odgovor.indexOf("\"port\"") >= 0 &&
          odgovor.indexOf(String(BROKER_PORT)) >= 0 &&
          posiljalac != IPAddress(0, 0, 0, 0)) {
        ipAdresa = posiljalac.toString();
        udp.stop();
        return true;
      }
    }
    delay(20);
  }

  udp.stop();
  return false;
}

void izaberiMQTTBroker() {
  String pronadjenaIp;
  if (pronadjiBrokerNaMrezi(pronadjenaIp)) {
    aktivniBrokerIp = pronadjenaIp;
    Serial.print("Discovery: pronadjen broker ");
    Serial.println(aktivniBrokerIp);
  } else {
    // Ne prepisujemo brokerIp u Preferences: ovo je samo fallback.
    aktivniBrokerIp = brokerIp;
    Serial.print("Discovery: nema odgovora, koristim sacuvani broker ");
    Serial.println(aktivniBrokerIp);
  }

  mqtt.setServer(aktivniBrokerIp.c_str(), BROKER_PORT);
}

// =====================================================
// MQTT
// =====================================================

bool spojiMQTT() {

  // Svako novo MQTT povezivanje osvezava IP (npr. DHCP promena).
  izaberiMQTTBroker();

  Serial.println();

  Serial.print(
    "MQTT povezivanje na: "
  );

  Serial.print(
    aktivniBrokerIp
  );

  Serial.print(
    ":"
  );

  Serial.println(
    BROKER_PORT
  );


  String statusTopic =
    topicStatus();


  String infoTopic =
    topicInfo();


  String commandTopic =
    topicCommand();


  unsigned long pocetak =
    millis();


  while (
    !mqtt.connected()
  ) {

    // -------------------------------------------------
    // LWT
    // -------------------------------------------------

    bool povezano =
      mqtt.connect(

        nodeId.c_str(),

        statusTopic.c_str(),

        0,

        true,

        "offline"
      );


    if (
      povezano
    ) {

      Serial.println(
        "✅ MQTT povezan."
      );


      // ===============================================
      // ONLINE
      // ===============================================

      mqtt.publish(
        statusTopic.c_str(),
        "online",
        true
      );


      // ===============================================
      // INFO
      // ===============================================

      objaviInfo();


      // ===============================================
      // COMMAND SUBSCRIPTION
      // ===============================================

      mqtt.subscribe(
        commandTopic.c_str()
      );


      Serial.print(
        "COMMAND subscription -> "
      );

      Serial.println(
        commandTopic
      );


      Serial.print(
        "STATUS -> online"
      );

      Serial.println();


      Serial.println(
        "INFO konfiguracija objavljena."
      );


      return true;
    }


    Serial.print(
      "MQTT greska, rc="
    );

    Serial.println(
      mqtt.state()
    );


    if (
      millis() - pocetak >=
      MQTT_TIMEOUT_MS
    ) {

      Serial.println(
        "❌ MQTT timeout."
      );

      return false;
    }


    delay(1000);
  }


  return true;
}


// =====================================================
// MERENJE + SLANJE
// =====================================================

void izvrsiMerenjeISlanje() {

  Serial.println();
  Serial.println(
    "Ocitavam SHT3-DIS..."
  );


  float temperatura =
    sht31.readTemperature();


  float vlaga =
    sht31.readHumidity();


  if (
    isnan(temperatura) ||
    isnan(vlaga)
  ) {

    Serial.println(
      "❌ Greska pri ocitavanju SHT3-DIS."
    );

    return;
  }


  Serial.print(
    "Temperatura: "
  );

  Serial.print(
    temperatura,
    2
  );

  Serial.println(
    " °C"
  );


  Serial.print(
    "Vlaga: "
  );

  Serial.print(
    vlaga,
    2
  );

  Serial.println(
    " %"
  );


  // ---------------------------------------------------
  // DATA TOPIC
  // ---------------------------------------------------

  String topic =
    topicData();


  // ---------------------------------------------------
  // JSON
  // ---------------------------------------------------

  char poruka[150];


  snprintf(

    poruka,

    sizeof(poruka),

    "{\"id\":\"%s\",\"temp\":%.2f,\"hum\":%.2f}",

    nodeId.c_str(),

    temperatura,

    vlaga
  );


  // ---------------------------------------------------
  // MQTT
  // ---------------------------------------------------

  if (
    mqtt.publish(
      topic.c_str(),
      poruka
    )
  ) {

    Serial.println();

    Serial.print(
      "DATA -> "
    );

    Serial.println(
      topic
    );


    Serial.print(
      "PORUKA -> "
    );

    Serial.println(
      poruka
    );

  }
  else {

    Serial.println(
      "❌ DATA nije poslata."
    );
  }
}


// =====================================================
// DEEP SLEEP
// =====================================================

void idiUSleep() {

  Serial.println();
  Serial.println("======================================");

  Serial.print(
    "Sledeće merenje za "
  );

  Serial.print(
    intervalSekundi
  );

  Serial.println(
    " sekundi."
  );


  // ---------------------------------------------------
  // STATUS SLEEPING
  // ---------------------------------------------------

  String statusTopic =
    topicStatus();


  mqtt.publish(
    statusTopic.c_str(),
    "sleeping",
    true
  );


  mqtt.loop();

  delay(200);


  // ---------------------------------------------------
  // MQTT DISCONNECT
  // ---------------------------------------------------

  mqtt.disconnect();


  // ---------------------------------------------------
  // WIFI OFF
  // ---------------------------------------------------

  WiFi.disconnect(
    true
  );


  WiFi.mode(
    WIFI_OFF
  );


  Serial.println(
    "MQTT diskonektovan."
  );

  Serial.println(
    "WiFi iskljucen."
  );


  // ---------------------------------------------------
  // TIMER ZA BUĐENJE
  // ---------------------------------------------------

  uint64_t sleepMikrosekunde =
    (uint64_t)intervalSekundi *
    1000000ULL;


  esp_sleep_enable_timer_wakeup(
    sleepMikrosekunde
  );


  Serial.println(
    "ESP32 ulazi u DEEP SLEEP."
  );

  Serial.println(
    "======================================"
  );


  Serial.flush();

  delay(100);


  esp_deep_sleep_start();
}


// =====================================================
// ČITANJE SA SERIAL MONITORA
// =====================================================

String procitajSerial() {

  while (true) {

    if (
      Serial.available() > 0
    ) {

      String linija =
        Serial.readStringUntil(
          '\n'
        );


      linija.trim();


      if (
        linija.length() > 0
      ) {

        return linija;
      }
    }


    delay(10);
  }
}


// =====================================================
// ČEKANJE IZBORA
// =====================================================

char cekajIzbor() {

  while (true) {

    if (
      Serial.available() > 0
    ) {

      char znak =
        Serial.read();


      while (
        Serial.available() > 0
      ) {

        Serial.read();
      }


      return znak;
    }


    delay(10);
  }
}