#pragma once
namespace wifiSetup {
String nextSsid,nextPass,notice;
uint32_t until=0;
bool radio=false,scanning=false;
String names[20]; int count=0;
void connectStored() {
  String ssid=prefs::get("ssid");
  if(ssid.length()) WiFi.begin(ssid.c_str(),prefs::get("password").c_str());
}
void start() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(true);
  radio=WiFi.softAP("Jarvice-C3",AP_PASSWORD,1,0,3);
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
  return notice="Проверяю подключение. При смене канала может потребоваться повторно открыть сеть Jarvice-C3.";
}
String scan() {
  if(until || scanning) return "Радиомодуль занят.";
  WiFi.scanDelete();
  count=0;
  // AP+STA returns to its home channel during scans. Allow time for all channels.
  scanning=WiFi.scanNetworks(true,false,false,500)==WIFI_SCAN_RUNNING;
  return notice=scanning?"Ищу сети 2,4 ГГц…":"Не удалось начать поиск.";
}
void tick() {
  if(scanning) {
    int n=WiFi.scanComplete();
    if(n!=WIFI_SCAN_RUNNING) {
      for(int i=0;i<n && count<20;i++){
        String s=WiFi.SSID(i); bool found=false;
        for(int k=0;k<count;k++) if(names[k]==s)found=true;
        if(!found && s.length())names[count++]=s;
      }
      WiFi.scanDelete(); scanning=false;
      notice=n<0?"Поиск не завершился. Повторите или введите SSID вручную.":
             count?"Выберите сеть.":"Сети не найдены. Введите SSID вручную.";
    }
  }
  if(!until)return;
  if(WiFi.status()==WL_CONNECTED && WiFi.SSID()==nextSsid && uint32_t(WiFi.localIP())) {
    DynamicJsonDocument updated(8500);updated.set(prefs::values);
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
  doc["ap"]=radio;doc["connecting"]=until!=0;doc["scanning"]=scanning;
  doc["wifiNote"]=notice;
  auto list=doc.createNestedArray("networks");
  for(int i=0;i<count;i++)list.add(names[i]);
}
}
