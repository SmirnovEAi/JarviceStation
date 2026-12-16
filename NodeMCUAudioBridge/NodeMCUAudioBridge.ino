#include <Arduino.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>

#include "secrets.h"
#include "ui.h"

ESP8266WebServer site(80);

namespace {
constexpr size_t MAX_CONFIG_BLOB = 12288;
constexpr char CONFIG_PATH[] = "/dashboard.cfg";
constexpr char STAGED_PATH[] = "/dashboard.new";
String serialLine;
bool discardLine = false;
bool storageReady = false;

bool equalKey(const String& key) {
  if (key.length() != strlen(BOARD_KEY)) return false;
  unsigned char difference = 0;
  for (size_t i = 0; i < key.length(); ++i) difference |= key[i] ^ BOARD_KEY[i];
  return difference == 0;
}

void sendStoredConfig(const char* path) {
  if (!LittleFS.exists(path)) {
    Serial.println(F("CFG EMPTY"));
    return;
  }
  File file = LittleFS.open(path, "r");
  if (!file || file.size() > MAX_CONFIG_BLOB) {
    Serial.println(F("CFG ERROR READ"));
    return;
  }
  Serial.print(F("CFG DATA "));
  uint8_t bytes[128];
  while (file.available()) {
    const size_t count = file.read(bytes, sizeof(bytes));
    if (!count) break;
    Serial.write(bytes, count);
    yield();
  }
  Serial.println();
}

void handleSerialLine(const String& line) {
  if (!line.startsWith("CFG ")) return;
  const int separator = line.indexOf(' ', 4);
  const int body = separator < 0 ? -1 : line.indexOf(' ', separator + 1);
  if (separator < 0 || !equalKey(line.substring(separator + 1, body < 0 ? line.length() : body))) {
    Serial.println(F("CFG ERROR KEY"));
    return;
  }
  const String operation = line.substring(4, separator);
  if (operation == "INFO") {
    Serial.print(F("CFG IP "));
    Serial.println(WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("offline"));
    return;
  }
  if (operation == "INIT" && !storageReady) {
    storageReady = LittleFS.format() && LittleFS.begin();
  }
  if (!storageReady) {
    Serial.println(F("CFG ERROR FS"));
  } else if (operation == "INIT") {
    Serial.println(F("CFG OK"));
  } else if (operation == "GET" || operation == "STAGED") {
    sendStoredConfig(operation == "GET" ? CONFIG_PATH : STAGED_PATH);
  } else if (operation == "PUT" && body >= 0) {
    const size_t length = line.length() - body - 1;
    if (!length || length > MAX_CONFIG_BLOB) {
      Serial.println(F("CFG ERROR SIZE"));
      return;
    }
    File file = LittleFS.open(STAGED_PATH, "w");
    const size_t written = file ? file.write(reinterpret_cast<const uint8_t*>(line.c_str() + body + 1), length) : 0;
    file.close();
    Serial.println(written == length ? F("CFG OK") : F("CFG ERROR WRITE"));
  } else if (operation == "COMMIT" && LittleFS.rename(STAGED_PATH, CONFIG_PATH)) {
    Serial.println(F("CFG OK"));
  } else {
    Serial.println(F("CFG ERROR COMMAND"));
  }
}

void pollSerialConfig() {
  while (Serial.available()) {
    const char byte = Serial.read();
    if (byte == '\n') {
      if (discardLine) Serial.println(F("CFG ERROR SIZE"));
      else handleSerialLine(serialLine);
      serialLine = String();
      discardLine = false;
    } else if (byte != '\r' && !discardLine) {
      discardLine = serialLine.length() >= MAX_CONFIG_BLOB + 128 || !serialLine.concat(byte);
    }
    yield();
  }
}
}

void sendJson(int status, const String &payload) {
  site.sendHeader("Cache-Control", "no-store");
  site.send(status, "application/json; charset=utf-8", payload);
}

bool authenticate() {
  if (site.authenticate("admin", ADMIN_PASSWORD)) return true;
  site.requestAuthentication();
  return false;
}

bool allowPost() {
  if (!authenticate()) return false;
  if (site.header("X-SmartBoard") == "1") return true;
  sendJson(403, R"({"ok":false,"message":"Запрос должен исходить со страницы платы."})");
  return false;
}

bool connectBridge(HTTPClient &http, WiFiClient &client, const char *path) {
  http.setTimeout(55000);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(client, String(BRIDGE_URL) + path)) return false;
  http.addHeader("X-Board-Key", BOARD_KEY);
  return true;
}

void proxy(const char *path, bool post) {
  if (post ? !allowPost() : !authenticate()) return;
  const String body = post ? site.arg("plain") : "";
  if (body.length() > 6144) {
    sendJson(413, R"({"ok":false,"message":"Конфигурация слишком большая."})");
    return;
  }
  WiFiClient client;
  HTTPClient http;
  if (!connectBridge(http, client, path)) {
    sendJson(502, R"({"ok":false,"message":"Проверьте адрес локального сервиса."})");
    return;
  }
  http.addHeader("Content-Type", "application/json");
  const int code = post ? http.POST(body) : http.GET();
  if (code > 0) {
    const String result = http.getString();
    sendJson(code, result);
  } else {
    sendJson(502, R"({"ok":false,"message":"Локальный сервис не отвечает."})");
  }
  http.end();
}


void setup() {
  Serial.begin(115200);
  if (strlen(ADMIN_PASSWORD) < 12 || strlen(BOARD_KEY) < 20 ||
      strstr(ADMIN_PASSWORD, "REPLACE_WITH") || strstr(BOARD_KEY, "REPLACE_WITH")) {
    Serial.println("Set real credentials in secrets.h.");
    return;
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  LittleFSConfig filesystemConfig;
  filesystemConfig.setAutoFormat(false);
  LittleFS.setConfig(filesystemConfig);
  storageReady = LittleFS.begin();
  site.collectHeaders("X-SmartBoard");
  site.on("/", HTTP_GET, [] {
    if (!authenticate()) return;
    site.sendHeader("Cache-Control", "no-store");
    site.sendHeader("X-Frame-Options", "DENY");
    site.send_P(200, "text/html; charset=utf-8", UI);
  });
  site.on("/config", HTTP_GET, [] { proxy("/config", false); });
  site.on("/config", HTTP_POST, [] { proxy("/config", true); });
  site.on("/oauth", HTTP_POST, [] { proxy("/oauth", true); });
  site.on("/run", HTTP_POST, [] { proxy("/run", true); });
  site.on("/tone", HTTP_POST, [] { proxy("/tone", true); });
  site.on("/stop", HTTP_POST, [] { proxy("/stop", true); });
  site.on("/playback", HTTP_GET, [] { proxy("/playback", false); });
  site.on("/capabilities", HTTP_GET, [] {
    if (authenticate()) sendJson(200, R"({"voice":false,"speaker":true})");
  });
  site.begin();
}

void loop() {
  pollSerialConfig();
  static bool wasConnected = false;
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !wasConnected) {
    Serial.printf("SmartBoard: http://%s/\n", WiFi.localIP().toString().c_str());
  }
  wasConnected = connected;
  site.handleClient();
  delay(2);
}
