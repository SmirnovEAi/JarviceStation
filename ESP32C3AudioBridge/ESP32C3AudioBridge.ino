#include <Arduino.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <LittleFS.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Create secrets.h from secrets.example.h before flashing"
#endif
#include "network.h"
#include "ui.h"

WebServer site(80);
bool ready = false;

#include "storage.h"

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
  storageReady = LittleFS.begin(false);
  if (xTaskCreate(storageTask, "usb-config", 6144, nullptr, 1, nullptr) != pdPASS) {
    Serial.println("USB storage task failed");
    return;
  }
  if (!WIFI_SSID[0]) {
    Serial.println("JarviceStation C3: USB only");
    return;  // storageTask runs independently of the HTTP server.
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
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
  ready = true;
}

void loop() {
  if (!ready) { delay(1000); return; }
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
