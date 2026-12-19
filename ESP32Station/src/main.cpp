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
#include "packed_page.h"
#include "profile.h"
#include "journal.h"
#include "../../ESP32C3AudioBridge/network.h"

std::atomic<bool> cancelled(false);

SemaphoreHandle_t guard;
TaskHandle_t worker;
bool busy=false;int checkedPlan=0,checkedMusic=0;
events::Event lastKind=events::Unknown;
bool sent=false;
uint32_t completion=0;

String queued, result="Готов к командам.";
String btStatus,btList;
unsigned long lastBt=0;
const char *fields[]={"speech","music","ALICE_FOLDER_ID","ALICE_API_KEY","OPENAI_API_KEY","OPENAI_MODEL","SMARTBOARD_YANDEX_HOME_TOKEN",
  "YANDEX_TV_ID","HA_URL","HA_TOKEN","SBER_TV_ENTITY","PC_URL","PC_KEY","SPOTIFY_ACCESS_TOKEN",
  "SPOTIFY_CLIENT_ID","SPOTIFY_REFRESH_TOKEN","YANDEX_CLIENT_ID","YANDEX_CLIENT_SECRET","PC_WOL_MAC_ADDR",
  "YOUTUBE_API_KEY","ANTHROPIC_API_KEY","ANTHROPIC_MODEL"};
void progress(const String& s){
  xSemaphoreTake(guard,portMAX_DELAY);result=s;xSemaphoreGive(guard);
}
#include "tunnel.h"
#include "webclient.h"
#include "station_vpn.h"
#include "speech_access.h"
#include "links.h"
#include "audio.h"
#include "chatgpt.h"
#include "service_tokens.h"
#include "cloud.h"
#include "ble_control.h"

void commandsTask(void*) {
  for(;;){
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    xSemaphoreTake(guard,portMAX_DELAY);
    String text; text=std::move(queued);
    xSemaphoreGive(guard);
    String answer;
    sent=false;lastKind=events::Unknown;
    if(text[0]>=3 && text[0]<=tunnel::importOp)portal::pauseTLS();
    if(text[0]==speechAccess::checkOp){
      lastKind=events::Config;
      answer=speechAccess::verify(text[1]=='a',sent);
    }else if(text[0]=='\x03'){
      lastKind=events::ChatLogin;
      answer=chat::exchange(text.substring(1));sent=!answer.length();
      if(sent){chat::modelCache="";answer="Вход в ChatGPT подтверждён.";}
    }else if(text[0]=='\x04'){
      lastKind=events::ChatLogout;answer=chat::disconnect(sent);
    }else if(text[0]=='\x05'){
      lastKind=events::ChatCheck;String access,slug;
      answer=chat::token(access);
      if(!answer.length())answer=chat::model(access,slug);
      sent=!answer.length();if(sent)answer="План ChatGPT доступен. Модель · "+slug;
    }else if(text[0]=='\x06'){
      lastKind=events::Config;answer=services::yandex(text.substring(1),sent);
    }else if(text[0]=='\x07'){
      lastKind=events::MusicCheck;answer=services::checkMusic(sent);
    }else if(text[0]>=tunnel::importOp && text[0]<=tunnel::pingOp){
      lastKind=events::Vpn;answer=tunnel::action(text,sent);
      if(text.length())mbedtls_platform_zeroize(text.begin(),text.length());
    }else answer=executeCommand(text);
    portal::resumeTLS();
    xSemaphoreTake(guard,portMAX_DELAY);
    result=cancelled?String("Остановлено."):answer;
    if(lastKind==events::ChatCheck||lastKind==events::Assistant)checkedPlan=sent?1:-1;
    if(lastKind==events::ChatLogout||lastKind==events::ChatLogin)checkedPlan=0;
    if(lastKind==events::Vpn)tunnel::note=result;
    if(lastKind==events::MusicCheck)checkedMusic=sent?1:-1;
    if(lastKind!=events::Unknown){
      auto phase=cancelled?events::Failed:sent?events::Done:events::Started;
      if(!sent && (text[0]==speechAccess::checkOp||lastKind==events::MusicCheck||lastKind==events::ChatCheck||lastKind==events::ChatLogin||lastKind==events::ChatLogout||lastKind==events::Assistant||lastKind==events::Alice||lastKind==events::Vpn))phase=events::Failed;
      events::add(lastKind,phase);events::save();
    }
    completion=millis();busy=false;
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
    auto kind=commands::parse(text.c_str()).kind;
    if(kind==commands::Gpt && d.containsKey("provider") && d["provider"]!=(alice::selected()?"alice":"openai"))
      return "Другой клиент сменил модель. Обновите страницу и проверьте выбор.";
    if(kind==commands::Stop){cancelled=true;result="Остановлено.";return "";}
    if(busy || wifiSetup::until || wifiSetup::scanning)return "Плата занята.";
    if(!worker)return "Не удалось запустить задачу команд.";
    if(uint8_t(text[0])<32)return "Проверьте команду.";
    launch(text);
  }else if(op=="vpn"){
    if(!worker || busy || wifiSetup::until || wifiSetup::scanning)return "Плата занята.";
    if(d["action"]=="off")launch(String(tunnel::offOp));
    else if(d["action"]=="forget")launch(String(tunnel::forgetOp));
    else if(d["action"]=="connect" || d["action"]=="ping"){
      if(WiFi.status()!=WL_CONNECTED || time(nullptr)<1700000000)return "Проверьте Wi-Fi и время.";
      bool ping=d["action"]=="ping";
      String region=d["country"]|tunnel::region();
      if(!tunnel::nodes())return "Сначала загрузите список VPN.";
      if(!subscription::includes(tunnel::locations(),region.c_str()))return "Проверьте страну VPN.";
      launch(String(ping?tunnel::pingOp:tunnel::connectOp)+region);
    }
    else if(d["action"]=="import"){
      String input=d["source"]|"";input.trim();
      if((!input.length()||input.startsWith("https://")) &&
         (WiFi.status()!=WL_CONNECTED || time(nullptr)<1700000000))return "Для загрузки подписки нужны Wi-Fi и точное время.";
      if(input.length()>subscription::maxManual)return "Слишком длинная ссылка или профиль.";
      launch(String(tunnel::importOp)+input);
    }else return "Неизвестное действие VPN.";
  }else if(op=="checkSpeech"){
    if(busy||!worker||wifiSetup::until||wifiSetup::scanning)return "Плата занята.";
    if(WiFi.status()!=WL_CONNECTED || time(nullptr)<1700000000)return "Для проверки нужны Wi-Fi и точное время.";
    if(d["source"]!="alice" && d["source"]!="speech")return "Выберите ключ для проверки.";
    bool useAlice=d["source"]=="alice";
    if(!prefs::get(speechAccess::field(useAlice)).length())return "Сохраните ключ в «Интеграциях».";
    launch(String(speechAccess::checkOp)+(useAlice?"a":"s"));
  }else if(op=="musicCheck"){
    if(busy||!worker||wifiSetup::until||wifiSetup::scanning)return "Плата занята.";
    launch(String(char(7)));
  }else if(op=="yandexCode"){
    String code=d["code"]|"";
    if(!code.length() || code.length()>1024 || busy || !worker || wifiSetup::until || wifiSetup::scanning)return "Проверьте код или дождитесь готовности платы.";
    launch(String(char(6))+code);
  }else if(op=="authFinish"||op=="authExit"||op=="authCheck"){
    if(busy||!worker||wifiSetup::until||wifiSetup::scanning)return "Плата занята.";
    if(op=="authFinish"){
      String code;
      if(!chat::accept(d,code))return "Вход отменён или истёк. Повторите авторизацию.";
      launch(String(char(3))+code);
    }else if(!profile::connected)return "Сначала войдите в ChatGPT.";
    else launch(String(char(op=="authExit"?4:5)));
  }else if(op=="clearEvents"){
    if(busy || !events::clear())return "Журнал не очищен.";
    result="Журнал очищен.";
  }else if(op=="stop"){cancelled=true;result="Остановлено.";}
  else if(op=="provider"){
    if(busy||wifiSetup::until)return "Плата занята.";
    if(d["provider"]!="alice" && d["provider"]!="openai")return "Неизвестная модель.";
    if(d["provider"]=="alice" && !alice::configured())return "Сначала сохраните ключ Алисы AI и ID каталога в Интеграциях.";
    if(alice::selected()==(d["provider"]=="alice"))return "";
    DynamicJsonDocument next(8500);
    if(!next.set(prefs::values))return "Не хватает памяти для изменения.";
    next["GPT_PROVIDER"]=d["provider"].as<String>();
    if(!prefs::save(next))return "Плата не подтвердила выбор модели.";
    events::add(events::Config,events::Done);events::save();
    result=alice::selected()?"На вопросы ДжарвисGPT отвечает Алиса AI.":"Для ДжарвисGPT выбран OpenAI.";
  }else if(op=="keys"){
    if(busy || wifiSetup::until)return "Дождитесь завершения операции.";
    DynamicJsonDocument next(8500);if(!next.set(prefs::values))return "Не хватает памяти для изменения.";
    for(auto name:fields){
      if(!d["values"].containsKey(name))continue;
      String value=d["values"][name]|"";value.trim();
      if(d["values"][name].isNull()){next[name]="";continue;}
      if(!strcmp(name,"ALICE_FOLDER_ID") && !alice::folderOK(value.c_str()))return "Проверьте ID каталога Яндекс Облака.";
      if(!strcmp(name,"ALICE_API_KEY") && (value.length()<20 || value.indexOf(' ')>=0))return "Проверьте API-ключ Алисы AI.";
      if(!strcmp(name,"PC_WOL_MAC_ADDR")){uint8_t mac[6];if(!services::macAddress(value,mac))return "Проверьте MAC-адрес ПК.";}
      if(!value.length() || value.length()>2048 || value.indexOf('\r')>=0 || value.indexOf('\n')>=0)return "Недопустимое значение.";
      next[name]=value;
    }
    if((next["PC_URL"]!=prefs::values["PC_URL"] && !d["values"].containsKey("PC_KEY")) ||
       (next["HA_URL"]!=prefs::values["HA_URL"] && !d["values"].containsKey("HA_TOKEN")))
      return "При изменении адреса задайте ключ этого сервера.";
    if(!prefs::save(next))return "Плата не подтвердила сохранение.";
    if(d["values"].containsKey(speechAccess::field(speechAccess::aliceKey())))speechAccess::status=0;
    checkedMusic=0;services::spotifyAccess="";events::add(events::Config,events::Done);events::save();
  }else if(op=="wifi" || op=="scan"){
    if(busy || wifiSetup::until || wifiSetup::scanning)return "Устройство занято.";
    if(op=="scan")wifiSetup::scan();
    else {
      String msg=wifiSetup::join(d["ssid"]|"",d["password"]|"");
      if(!wifiSetup::until)return msg;
    }
  }else if(op=="inviteAudio"){
    return links::invite(d);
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
String control(const char* input,bool secure=true,bool cable=false){
  size_t capacity=strstr(input,"\"peers\"")?10000:6500;
  if((cable && strstr(input,"\"usbNode\"")) || strstr(input,"\"op\":\"node\"") || strstr(input,"\"op\": \"node\""))
    capacity=std::max(size_t(2304),strlen(input)+1450);
  DynamicJsonDocument d(capacity);
  if(deserializeJson(d,input))return R"({"ok":false,"message":"Проверьте JSON."})";
  if(!secure && d["op"]=="vpn")return R"({"ok":false,"message":"Откройте сайт платы по HTTPS."})";
  if(xSemaphoreTake(guard,pdMS_TO_TICKS(2500))!=pdTRUE)return R"({"ok":false,"message":"Плата занята."})";
  if(d["op"]=="bleStart"||d["op"]=="bleStop"){
    direct::setupRequest(d,secure);
    String reply=jsonString(d);xSemaphoreGive(guard);return reply;
  }
  if(d["op"]=="yandexStart"){
    String id=prefs::get("YANDEX_CLIENT_ID");d.clear();d["ok"]=bool(id.length());
    if(id.length())d["url"]="https://oauth.yandex.ru/authorize?response_type=code&client_id="+encodeText(id);
    else d["message"]="Сохраните Client ID и секрет приложения Яндекса.";
    String reply=jsonString(d);xSemaphoreGive(guard);return reply;
  }
  if(d["op"]=="authStart" || d["op"]=="events"){
    bool login=d["op"]=="authStart";d.clear();d["ok"]=true;
    if(login){
      String url;
      if(!busy && !wifiSetup::until && WiFi.status()==WL_CONNECTED && time(nullptr)>1700000000)url=chat::start();
      if(!url.length()){d["ok"]=false;d["message"]="Проверьте сеть, время и доступность платы.";}
      else d["url"]=url;
    }else events::exportList(d);
    String reply=jsonString(d);xSemaphoreGive(guard);return reply;
  }
  if(d["op"]=="node" || d["op"]=="peers" || (cable && d["op"]=="usbNode")){
    String response;
    if(d["op"]=="node" || d["op"]=="usbNode")response=links::exchange(d,nullptr,d["op"]=="usbNode");
    else {
      if(secure && d["visit"]==true && d["id"].is<const char*>()){
        // Register only a display name. The owner must opt into audio locally.
        String id=d["id"].as<String>(),name=d["name"]|"Браузер";
        d.clear();d["id"]=id;d["name"]=name;d.createNestedArray("dev");
        links::exchange(d,nullptr);
      }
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
    d["provider"]=alice::selected()?"alice":"openai";
    d["planCheck"]=checkedPlan;d["musicCheck"]=checkedMusic;
    d["clockOK"]=time(nullptr)>1700000000;
    d["sttCode"]=speechAccess::status.load();
    d["sttSource"]=speechAccess::aliceKey()?"alice":"speech";
    if(!busy)netCheck.report(d);
    d["chatgpt"]=profile::connected.load()?"saved":profile::damaged?"error":profile::legacy&&!profile::loggedOut?"legacy":"empty";
    d["board"]="ESP32-C3";d["heap"]=ESP.getFreeHeap();d["largest"]=ESP.getMaxAllocHeap();d["storage"]=prefs::mounted;d["busy"]=busy;
    d["result"]=result.c_str();d["bt"]=btStatus.c_str();
    auto devices=d.createNestedArray("devices");
    if(btList.length()) { DynamicJsonDocument list(2200); if(!deserializeJson(list,btList))devices.set(list.as<JsonArray>()); }
    wifiSetup::status(d);tunnel::status(d);direct::status(d);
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
  if(size==33 && bytes[0]==0xA5){
    xSemaphoreTake(guard,portMAX_DELAY);
    bool ok=!busy && !wifiSetup::until && profile::migrate(bytes.get()+1);
    mbedtls_platform_zeroize(bytes.get(),size);
    events::add(events::ChatImport,ok?events::Done:events::Failed);events::save();
    xSemaphoreGive(guard);
    Serial.println(ok?"CFG OK":"CFG ERROR IMPORT");return;
  }
  auto payload=control((char*)bytes.get(),true,true);
  String response=prefs::b64((const uint8_t*)payload.c_str(),payload.length());
  Serial.print("CFG DATA ");Serial.println(response);
}
#define JARVICE_STATION_USB
#include "../../ESP32C3AudioBridge/storage.h"

#include "portal.h"
void setup(){
  // A 2048-byte PCM block expands twice (JSON and CFG Base64).
  Serial.setRxBufferSize(4096);
  Serial.begin(115200);Serial1.begin(115200,SERIAL_8N1,0,1);
  pinMode(9,INPUT_PULLUP);
  if(strlen(BOARD_KEY)<20 || strlen(ADMIN_PASSWORD)<12 || strlen(AP_PASSWORD)<12 ||
     strstr(BOARD_KEY,"REPLACE_WITH") || !strcmp(AP_PASSWORD,"REPLACE_WITH_AP_PASSWORD"))return;
  guard=xSemaphoreCreateMutex();if(!guard)return;
  prefs::begin();storageReady=prefs::mounted;
  wifiSetup::start();
  profile::begin();events::begin();events::add(events::Boot,events::Done);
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
  if(!busy && completion && millis()-completion>180000){result="Готов к командам.";completion=0;}
  if(!busy && chat::pending.state.length() && millis()-chat::pending.started>=300000)chat::pending=chat::Attempt();
  wifiSetup::tick();
  if(direct::state==direct::Starting && millis()-direct::started>=900 && !busy){
    // Let HTTPS finish delivering the PIN before reclaiming idle TLS sessions.
    xSemaphoreGive(guard);portal::reserve();xSemaphoreTake(guard,portMAX_DELAY);
  }
  direct::tick();
  static uint32_t lastCheck=0;
  auto &lastAttempt=tunnel::lastAttempt;
  uint32_t now=millis();
  if(!busy && worker && !wifiSetup::until && !wifiSetup::scanning && tunnel::enabled() && now-lastCheck>=2500){
    lastCheck=now;
    if(WiFi.status()!=WL_CONNECTED){tunnel::ready=false;lastAttempt=0;}
    else if(time(nullptr)>1700000000){
      if(tunnel::ready && !tunnel::up()){tunnel::ready=false;lastAttempt=0;}
      if(!tunnel::ready && (!lastAttempt||now-lastAttempt>120000)){
        lastAttempt=now;launch(String(tunnel::bootOp));
      }
    }
  }
  bool down=digitalRead(9)==LOW;
  if(down && !pushed && !busy && worker && !wifiSetup::until)launch("\x01");
  if(!busy && worker && !wifiSetup::until && !wifiSetup::scanning && links::prepare())launch("\x02");
  pushed=down;
  xSemaphoreGive(guard);
  delay(2);
}
