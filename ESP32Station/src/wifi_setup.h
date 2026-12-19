#pragma once
#include <esp_wifi.h>
namespace wifiSetup {
String nextSsid,nextPass,notice;
uint32_t until=0;
bool radio=false,scanning=false;
bool resumeAuto=false;
uint32_t scheduled=0,scanStarted=0;
unsigned retries=0;
String names[20]; int count=0;
void connectStored() {
  String ssid=prefs::get("ssid");
  if(ssid.length()) WiFi.begin(ssid.c_str(),prefs::get("password").c_str());
}
void start() {
  WiFi.persistent(false);
  bool known=prefs::get("ssid").length()>0;
  WiFi.mode(known?WIFI_STA:WIFI_AP_STA);
  WiFi.setSleep(false);  // Low-latency audio. Keep the radio awake on external power.
  WiFi.setAutoReconnect(true);
  if(!known)radio=WiFi.softAP("Jarvice-C3",AP_PASSWORD,1,0,3);
  connectStored();
  configTime(0,0,"pool.ntp.org","time.cloudflare.com");
}
void restore() {
  nextPass=""; nextSsid=""; until=0;
  WiFi.disconnect(false,false);
  connectStored();
}
String join(String ssid,String password) {
  if(!prefs::mounted)return "Память недоступна.";
  if(until || scanning)return "Сначала дождитесь окончания поиска или подключения.";
  if(!ssid.length() || ssid.length()>32 || password.length()>63 || (password.length() && password.length()<8))
    return "Проверьте SSID и длину пароля.";
  nextSsid=ssid;nextPass=password;
  WiFi.disconnect(false,false);
  WiFi.begin(ssid.c_str(),password.c_str());
  until=millis()+25000;
  return notice="Проверяю подключение. При потере связи выберите Jarvice-C3 через 30 секунд.";
}
String scan() {
  if(until || scanning) return "Радиомодуль занят.";
  WiFi.scanDelete();count=0;retries=0;
  // A background attempt to rejoin the missing SSID takes priority over a scan.
  // Leave an established connection alone and keep the setup AP running.
  resumeAuto=WiFi.getAutoReconnect();
  if(WiFi.status()!=WL_CONNECTED){
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false,false);
  }
  scheduled=(millis()+250)|1u;
  scanning=true;
  return notice="Ищу сети 2,4 ГГц…";
}
void tick() {
  if(scanning && scheduled && int32_t(millis()-scheduled)>=0){
    if(WiFi.scanNetworks(true,false,false,180)==WIFI_SCAN_RUNNING){
      scheduled=0;scanStarted=millis();
    }
    else if(++retries<4){
      if(WiFi.status()!=WL_CONNECTED){
        WiFi.setAutoReconnect(false);
        WiFi.disconnect(false,false);
      }
      scheduled=(millis()+450)|1u;
    }else{
      WiFi.setAutoReconnect(resumeAuto);
      scheduled=0;scanning=false;notice="Повторите поиск или введите SSID вручную.";
    }
  }
  if(scanning && !scheduled) {
    // In AP+STA mode the radio must return to its home channel between scans.
    // Arduino's per-channel timeout can expire before the IDF scan-done event.
    if(!(WiFi.getStatusBits()&WIFI_SCAN_DONE_BIT)){
      if(millis()-scanStarted<16000)return;
      esp_wifi_scan_stop();
    }
    int n=WiFi.scanComplete();
    if(n!=WIFI_SCAN_RUNNING) {
      for(int i=0;i<n && count<20;i++){
        String s=WiFi.SSID(i); bool found=false;
        for(int k=0;k<count;k++) if(names[k]==s)found=true;
        if(!found && s.length())names[count++]=s;
      }
      WiFi.scanDelete(); scanning=false;
      WiFi.setAutoReconnect(resumeAuto);
      notice=n<0?"Поиск не завершился. Повторите или введите SSID вручную.":
             count?"Выберите сеть.":"Сети не найдены. Введите SSID вручную.";
    }
  }
  static uint32_t lastGood=millis(),onlineSince=0;
  if(WiFi.status()!=WL_CONNECTED)onlineSince=0;
  else if(!onlineSince)onlineSince=millis();
  if(radio && onlineSince && millis()-onlineSince>30000 && !until && !scanning && !WiFi.softAPgetStationNum()){
    WiFi.softAPdisconnect(true);
    radio=bool(WiFi.getMode()&WIFI_AP);
  }
  if(!until){
    if(WiFi.status()==WL_CONNECTED || scanning)lastGood=millis();
    else if(millis()-lastGood>24000){
      lastGood=millis();
      if(!radio)radio=WiFi.softAP("Jarvice-C3",AP_PASSWORD,1,0,3);
      if(prefs::get("ssid").length()){WiFi.disconnect(false,false);connectStored();}
    }
    return;
  }
  if(WiFi.status()==WL_CONNECTED && WiFi.SSID()==nextSsid && uint32_t(WiFi.localIP())) {
    DynamicJsonDocument updated(8500);if(!updated.set(prefs::values)){notice="Не хватает памяти.";restore();return;}
    updated["ssid"]=nextSsid;updated["password"]=nextPass;
    if(prefs::save(updated)){
      until=0; nextSsid="";nextPass="";notice="Wi-Fi подключён. Настройки сохранены на ESP32.";
    }else{notice="Ошибка записи. Возвращаю прежнюю сеть.";restore();}
  }else if(int32_t(millis()-until)>=0){
    notice="Сеть не ответила. Проверьте имя и пароль. Прежние настройки сохранены.";restore();
  }
}
void status(JsonDocument& doc) {
  bool online=WiFi.status()==WL_CONNECTED;
  doc["wifi"]=online?WiFi.SSID():String("");
  doc["ip"]=online?WiFi.localIP().toString():String("");
  doc["rssi"]=online?WiFi.RSSI():0;doc["ap"]=radio;doc["connecting"]=until!=0;doc["scanning"]=scanning;
  doc["wifiNote"]=notice;
  auto list=doc.createNestedArray("networks");
  for(int i=0;i<count;i++)list.add(names[i]);
}
}
