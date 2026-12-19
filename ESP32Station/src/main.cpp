#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include "lan_private.h"
#include <memory>
#include <atomic>
#include <time.h>
#include "secrets.h"
#include "commands.h"
#include "settings.h"
#include "wifi_setup.h"
#include "page.h"
#include "../../ESP32C3AudioBridge/network.h"

std::atomic<bool> cancelled(false);

SemaphoreHandle_t guard;
TaskHandle_t worker;
bool busy=false;
String queued, result="Готов к командам.";
String btStatus,btList;
unsigned long lastBt=0;
const char *fields[]={"speech","music","OPENAI_API_KEY","OPENAI_MODEL","SMARTBOARD_YANDEX_HOME_TOKEN",
  "YANDEX_TV_ID","HA_URL","HA_TOKEN","SBER_TV_ENTITY","PC_URL","PC_KEY","SPOTIFY_ACCESS_TOKEN",
  "YOUTUBE_API_KEY","ANTHROPIC_API_KEY","ANTHROPIC_MODEL"};
void progress(const String& s){
  xSemaphoreTake(guard,portMAX_DELAY);result=s;xSemaphoreGive(guard);
}
#include "webclient.h"
#include "links.h"
#include "audio.h"
#include "cloud.h"

void commandsTask(void*) {
  for(;;){
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    xSemaphoreTake(guard,portMAX_DELAY);
    String text; text=std::move(queued);
    xSemaphoreGive(guard);
    String answer=executeCommand(text);
    xSemaphoreTake(guard,portMAX_DELAY);
    result=cancelled?String("Остановлено."):answer;
    busy=false;
    xSemaphoreGive(guard);
  }
}
void launch(String text) {
  queued=std::move(text);busy=true;cancelled=false;
  result="Выполняю…"; xTaskNotifyGive(worker);
}
void readBt(){
  static String line;
  while(Serial1.available()){
    char c=Serial1.read();
    if(c=='\n'){
      DynamicJsonDocument msg(2200);
      if(!deserializeJson(msg,line) && msg["sender"]==1 && msg["state"].is<const char*>()){
        btStatus=msg["state"].as<String>(); lastBt=millis();
        btList="";serializeJson(msg["items"],btList);
      }
      line="";
    }else if(line.length()<1400 && c!='\r')line+=c;
  }
  if(lastBt && millis()-lastBt>6500){btStatus="";btList="";lastBt=0;}
}
String handle(JsonDocument& d){
  String op=d["op"]|"";
  if(op=="run"){
    String text=d["text"]|""; text.trim();
    if(!text.length() || text.length()>4096)return "Проверьте длину команды.";
    if(commands::parse(text.c_str()).kind==commands::Stop){cancelled=true;result="Остановлено.";return "";}
    if(busy || wifiSetup::until || wifiSetup::scanning)return "Плата занята.";
    if(!worker)return "Не удалось запустить задачу команд.";
    if(uint8_t(text[0])<32)return "Проверьте команду.";
    launch(text);
  }else if(op=="stop"){cancelled=true;result="Остановлено.";}
  else if(op=="keys"){
    if(busy || wifiSetup::until)return "Дождитесь завершения операции.";
    DynamicJsonDocument next(8500);if(!next.set(prefs::values))return "Не хватает памяти для изменения.";
    for(auto name:fields){
      if(!d["values"].containsKey(name))continue;
      String value=d["values"][name]|"";value.trim();
      if(!value.length() || value.length()>2048 || value.indexOf('\r')>=0 || value.indexOf('\n')>=0)return "Недопустимое значение.";
      next[name]=value;
    }
    if(!prefs::save(next))return "Плата не подтвердила сохранение.";
  }else if(op=="wifi" || op=="scan"){
    if(busy || wifiSetup::until || wifiSetup::scanning)return "Устройство занято.";
    if(op=="scan")wifiSetup::scan();
    else {
      String msg=wifiSetup::join(d["ssid"]|"",d["password"]|"");
      if(!wifiSetup::until)return msg;
    }
  }else if(op=="route"){
    if(busy || wifiSetup::until)return "Дождитесь завершения операции.";
    links::syncRing();
    return links::change(d);
  }else if(op=="btScan" || op=="btPair" || op=="btOff"){
    if(!lastBt)return "Передатчик не подключён.";
    if(op=="btPair"){
      String id=d["id"]|"";
      if(id.length()!=12)return "Неверный адрес.";
      for(char c:id)if(!isxdigit(c))return "Неверный адрес.";
      Serial1.println("PAIR "+id);
    }else Serial1.println(op=="btScan"?"SCAN":"OFF");
  }else if(op!="status")return "Неизвестная операция.";
  return "";
}
String control(const char* input){
  size_t capacity=strstr(input,"\"peers\"")?10000:6500;
  if(strstr(input,"\"op\":\"node\"") || strstr(input,"\"op\": \"node\""))
    capacity=std::max(size_t(2304),strlen(input)+1450);
  DynamicJsonDocument d(capacity);
  if(deserializeJson(d,input))return R"({"ok":false,"message":"Проверьте JSON."})";
  if(xSemaphoreTake(guard,pdMS_TO_TICKS(2500))!=pdTRUE)return R"({"ok":false,"message":"Плата занята."})";
  if(d["op"]=="node" || d["op"]=="peers"){
    String response;
    if(d["op"]=="node")response=links::exchange(d,nullptr);
    else {
      d.clear();d["ok"]=true;links::status(d);response=d.overflowed()?String(""):jsonString(d);
    }
    xSemaphoreGive(guard);
    if(!response.length())return R"({"ok":false,"message":"Слишком много устройств."})";
    return response;
  }
  String err=handle(d);
  d.clear();d["ok"]=!err.length();
  if(err.length()) d["message"]=err;
  else {
    d["board"]="ESP32-C3";d["heap"]=ESP.getFreeHeap();d["largest"]=ESP.getMaxAllocHeap();d["storage"]=prefs::mounted;d["busy"]=busy;
    d["result"]=result.c_str();d["bt"]=btStatus.c_str();
    auto devices=d.createNestedArray("devices");
    if(btList.length()) { DynamicJsonDocument list(2200); if(!deserializeJson(list,btList))devices.set(list.as<JsonArray>()); }
    wifiSetup::status(d);
    auto keys=d.createNestedArray("services");
    for(auto k:fields)if(prefs::values[k].is<const char*>() && strlen(prefs::values[k]))keys.add(k);
  }
  String out=d.overflowed()?String(R"({"ok":false,"message":"Недостаточно памяти."})"):jsonString(d);
  xSemaphoreGive(guard);return out;
}
void stationUsb(const char* encoded){
  size_t len=strlen(encoded),size=0;
  prefs::Ptr bytes(new(std::nothrow) uint8_t[len+1]);
  if(len>10000 || !bytes || mbedtls_base64_decode(bytes.get(),len,&size,(uint8_t*)encoded,len) || size>7200){
    Serial.println("CFG ERROR FORMAT");return;
  }
  bytes[size]=0;
  auto payload=control((char*)bytes.get());
  String response=prefs::b64((const uint8_t*)payload.c_str(),payload.length());
  Serial.print("CFG DATA ");Serial.println(response);
}
#define JARVICE_STATION_USB
#include "../../ESP32C3AudioBridge/storage.h"

#include "portal.h"
void setup(){
  Serial.begin(115200);Serial1.begin(115200,SERIAL_8N1,0,1);
  pinMode(9,INPUT_PULLUP);
  if(strlen(BOARD_KEY)<20 || strlen(ADMIN_PASSWORD)<12 || strlen(AP_PASSWORD)<12 ||
     strstr(BOARD_KEY,"REPLACE_WITH") || !strcmp(AP_PASSWORD,"REPLACE_WITH_AP_PASSWORD"))return;
  guard=xSemaphoreCreateMutex();if(!guard)return;
  prefs::begin();storageReady=prefs::mounted;
  wifiSetup::start();
  xTaskCreate(commandsTask,"station",16384,nullptr,1,&worker);
  xTaskCreate(storageTask,"usb",8192,nullptr,1,nullptr);
  portal::start();links::begin();
}
void loop(){
  if(!guard){delay(500);return;}
  portal::tick();links::tick();
  static bool pushed=true;
  xSemaphoreTake(guard,portMAX_DELAY);
  readBt();
  wifiSetup::tick();
  bool down=digitalRead(9)==LOW;
  if(down && !pushed && !busy && worker && !wifiSetup::until)launch("\x01");
  if(!busy && worker && !wifiSetup::until && !wifiSetup::scanning && links::prepare())launch("\x02");
  pushed=down;
  xSemaphoreGive(guard);
  delay(2);
}
