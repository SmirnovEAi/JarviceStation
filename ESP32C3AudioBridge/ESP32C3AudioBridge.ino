#include <Arduino.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <LittleFS.h>

#if __has_include("secrets.h")
#include "secrets.h"
#elif defined(JARVICE_TEST_BUILD)
#include "secrets.example.h"
#else
#error "Create secrets.h from secrets.example.h before flashing"
#endif
#include "network.h"
#include "ui.h"

WebServer site(80);

namespace {
constexpr size_t MAX_CONFIG_BLOB = 12288;
constexpr size_t MAX_AUTH_BLOB = 24576;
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
  if (!file || file.size() > MAX_AUTH_BLOB) {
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
  String operation = line.substring(4, separator);
  const bool auth = operation.startsWith("AUTH");
  if (auth) operation.remove(0, 4);
  const char* target = auth ? "/chatgpt.cfg" : CONFIG_PATH;
  const char* staged = auth ? "/chatgpt.new" : STAGED_PATH;
  if (operation == "INFO") {
    Serial.print(F("CFG IP "));
    Serial.println(WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("offline"));
    return;
  }
  if (!auth && operation == "INIT" && !storageReady) {
    storageReady = LittleFS.begin(true);
  }
  if (!storageReady) {
    Serial.println(F("CFG ERROR FS"));
  } else if (!auth && operation == "INIT") {
    Serial.println(F("CFG OK"));
  } else if (operation == "GET" || operation == "STAGED") {
    sendStoredConfig(operation == "GET" ? target : staged);
  } else if (operation == "PUT" && body >= 0) {
    const size_t length = line.length() - body - 1;
    if (!length || length > (auth ? MAX_AUTH_BLOB : MAX_CONFIG_BLOB)) {
      Serial.println(F("CFG ERROR SIZE"));
      return;
    }
    File file = LittleFS.open(staged, "w");
    const size_t written = file ? file.write(reinterpret_cast<const uint8_t*>(line.c_str() + body + 1), length) : 0;
    file.close();
    Serial.println(written == length ? F("CFG OK") : F("CFG ERROR WRITE"));
  } else if (operation == "COMMIT" && LittleFS.rename(staged, target)) {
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
      discardLine = serialLine.length() >= MAX_AUTH_BLOB + 128 || !serialLine.concat(byte);
    }
    yield();
  }
}
}

// HTTP calls can block while the bridge refreshes OAuth over this same USB port.
void storageTask(void*) {
  for (;;) {
    pollSerialConfig();
    vTaskDelay(pdMS_TO_TICKS(10));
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
  if (body.length() > 24576) {
    sendJson(413, R"({"ok":false,"message":"Конфигурация слишком большая."})");
    return;
  }
  if (!vpnReady()) {
    sendJson(503, R"({"ok":false,"message":"VPN ещё не готов."})");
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
  storageReady = LittleFS.begin(false);
  xTaskCreate(storageTask, "usb-config", 6144, nullptr, 1, nullptr);
  startClock();
  static const char* headers[] = {"X-SmartBoard"};
  site.collectHeaders(headers, 1);
  site.on("/", HTTP_GET, [] {
    if (!authenticate()) return;
    site.sendHeader("Cache-Control", "no-store");
    site.sendHeader("X-Frame-Options", "DENY");
    site.send_P(200, "text/html; charset=utf-8", UI);
  });
  site.on("/config", HTTP_GET, [] { proxy("/config", false); });
  site.on("/config", HTTP_POST, [] { proxy("/config", true); });
  site.on("/oauth", HTTP_POST, [] { proxy("/oauth", true); });
  site.on("/wake", HTTP_POST, [] {
    if (!allowPost()) return;
    if (wakePc()) sendJson(200, R"({"ok":true,"message":"Пакет Wake-on-LAN отправлен."})");
    else sendJson(503, R"({"ok":false,"message":"Проверьте Wi-Fi и MAC-адрес ПК в прошивке."})");
  });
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
  maintainVpn();
  static bool wasConnected = false;
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !wasConnected) {
    Serial.printf("SmartBoard: http://%s/\n", WiFi.localIP().toString().c_str());
  }
  wasConnected = connected;
  site.handleClient();
  delay(2);
}
