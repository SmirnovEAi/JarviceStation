#pragma once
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
#ifdef JARVICE_STATION_USB
  if (operation == "STATION" && body >= 0) {
    stationUsb(line.c_str()+body+1);
    return;
  }
#endif
  const bool auth = operation.startsWith("AUTH");
  if (auth) operation.remove(0, 4);
  const char* target = auth ? "/chatgpt.cfg" : CONFIG_PATH;
  const char* staged = auth ? "/chatgpt.new" : STAGED_PATH;
  if (!auth && operation == "WAKE") {
    Serial.println(wakePc() ? F("CFG OK") : F("CFG ERROR WOL"));
    return;
  }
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

