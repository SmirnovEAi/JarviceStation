#pragma once
#include <NimBLEDevice.h>
#include <esp_wifi.h>
#include "ble_frames.h"
String handle(JsonDocument&);

namespace direct {
const char serviceId[]="2ac01100-ad10-4ffb-80a1-5e9336f8ca00";
const char writeId[]="2ac01101-ad10-4ffb-80a1-5e9336f8ca00";
const char readId[]="2ac01102-ad10-4ffb-80a1-5e9336f8ca00";
enum State {Off,Starting,Waiting,Linked,Closing,Failed};
std::atomic<int> state(Off);
uint32_t pin=0,started=0;
std::atomic<uint32_t> session(0);
std::atomic<bool> disconnected(false);
struct Message {uint32_t generation;char text[maxLine+1];};
QueueHandle_t mailbox=nullptr;
NimBLECharacteristic *response=nullptr;
Input input;
bool trusted(NimBLEConnInfo& peer){
  return peer.isEncrypted() && peer.isAuthenticated() && peer.getSecKeySize()==16;
}
struct Access: NimBLEServerCallbacks {
  uint32_t onPassKeyDisplay() override {return pin;}
  void onConnect(NimBLEServer* server,NimBLEConnInfo& peer) override {
    if(state!=Waiting || !NimBLEDevice::startSecurity(peer.getConnHandle()))server->disconnect(peer);
  }
  void onAuthenticationComplete(NimBLEConnInfo& peer) override {
    int expected=Waiting;
    if(!trusted(peer)||!state.compare_exchange_strong(expected,Linked))
      NimBLEDevice::getServer()->disconnect(peer);
  }
  void onDisconnect(NimBLEServer*,NimBLEConnInfo&,int) override {
    disconnected=true;input.reset();++session;
  }
} access;
struct Writes: NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *c,NimBLEConnInfo& peer) override {
    if(!trusted(peer)||state!=Linked||disconnected)return;
    auto value=c->getValue();
    input.add(value.data(),value.size(),[](const char *line){
      Message msg={};msg.generation=session;
      if(line)strcpy(msg.text,line);
      xQueueSend(mailbox,&msg,0);
      mbedtls_platform_zeroize(&msg,sizeof(msg));
    });
    c->setValue("");
  }
} writes;
bool begin(){
  if(!mailbox)mailbox=xQueueCreate(1,sizeof(Message));
  // C3 shares one radio. IDF aborts if Wi-Fi power saving is disabled at BT startup.
  if(!mailbox || ESP.getFreeHeap()<65000 || !WiFi.setSleep(WIFI_PS_MIN_MODEM))return false;
  wifi_ps_type_t ps=WIFI_PS_NONE;
  if(esp_wifi_get_ps(&ps)!=ESP_OK || ps==WIFI_PS_NONE)return false;
  if(!NimBLEDevice::init("Jarvice-C3"))return false;
  NimBLEDevice::setSecurityAuth(false,true,true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  NimBLEDevice::setSecurityPasskey(pin);
  auto *server=NimBLEDevice::createServer();
  if(!server)return false;
  server->setCallbacks(&access,false);
  server->advertiseOnDisconnect(false);
  auto *svc=server->createService(serviceId);
  if(!svc)return false;
  auto *rx=svc->createCharacteristic(writeId,NIMBLE_PROPERTY::WRITE|NIMBLE_PROPERTY::WRITE_ENC|NIMBLE_PROPERTY::WRITE_AUTHEN,512);
  response=svc->createCharacteristic(readId,NIMBLE_PROPERTY::READ|NIMBLE_PROPERTY::READ_ENC|NIMBLE_PROPERTY::READ_AUTHEN,512);
  if(!rx||!response)return false;
  rx->setCallbacks(&writes);response->setValue("{\"ready\":true}");
  if(!server->start())return false;
  auto *adv=NimBLEDevice::getAdvertising();
  adv->enableScanResponse(true);
  if(!adv->addServiceUUID(serviceId)||!adv->setName("Jarvice-C3"))return false;
  state=Waiting;
  return adv->start();
}
void end(bool failed=false){
  state=Closing;
  if(NimBLEDevice::isInitialized()){
    NimBLEDevice::stopAdvertising();
    NimBLEDevice::deinit(true);
  }
  if(!NimBLEDevice::isInitialized())WiFi.setSleep(false);
  input.reset();response=nullptr;
  if(mailbox){vQueueDelete(mailbox);mailbox=nullptr;}
  ++session;disconnected=false;pin=0;
  state=failed?Failed:Off;
}
// Called under the station lock. Only the initiating admin receives the PIN.
void setupRequest(JsonDocument &d,bool secure){
  bool start=d["op"]=="bleStart";
  d.clear();
  if(!secure){d["message"]="Для управления Bluetooth LE нужен HTTPS или USB.";return;}
  if(!start){
    if(state!=Off && state!=Failed)state=Closing;
    else state=Off;
    d["ok"]=true;return;
  }
  if((state!=Off && state!=Failed)||busy||wifiSetup::scanning||wifiSetup::until){
    d["message"]="Завершите текущий сеанс или дождитесь окончания операции.";return;
  }
  do{pin=100000+esp_random()%900000;}while(pin==123456);
  started=millis();++session;state=Starting;
  d["ok"]=true;d["pin"]=pin;
}
void status(JsonDocument& d){
  const char *names[]={"off","starting","waiting","linked","closing","failed"};
  d["bleState"]=names[state.load()];
}
void process(Message &msg){
  if(session!=msg.generation||disconnected||state!=Linked)return;
  DynamicJsonDocument req(1800);
  bool valid=!deserializeJson(req,msg.text);
  uint32_t num=req["seq"]|0u;
  const char *op=req["op"]|"";
  String problem;
  if(!valid||!allowed(op))problem="Доступны только связь, Wi-Fi и текстовые команды.";
  else problem=handle(req);
  DynamicJsonDocument reply(1250);
  reply["seq"]=num;reply["ok"]=!problem.length();
  if(problem.length())reply["message"]=problem;
  reply["busy"]=busy;reply["connecting"]=wifiSetup::until!=0;reply["scanning"]=wifiSetup::scanning;
  if(WiFi.status()==WL_CONNECTED)reply["ip"]=WiFi.localIP().toString();
  if(req["list"]==true){
    reply["note"]=wifiSetup::notice.c_str();
    auto networks=reply.createNestedArray("networks");
    unsigned first=req["offset"]|0u;
    for(unsigned i=first;i<unsigned(wifiSetup::count)&&i-first<5;i++)networks.add(wifiSetup::names[i].c_str());
    reply["more"]=first<unsigned(wifiSetup::count)&&wifiSetup::count-first>5;
  }else{
    unsigned first=req["offset"]|0u;
    if(first>result.length() || (first<result.length() && (uint8_t(result[first])&0xc0)==0x80))first=0;
    unsigned next=std::min(unsigned(result.length()),first+160);
    while(next>first&&next<result.length()&&(uint8_t(result[next])&0xc0)==0x80)--next;
    String text=result.substring(first,next);
    reply["result"]=text;
    reply["more"]=next<result.length();reply["next"]=next;
  }
  String out=jsonString(reply);
  if(reply.overflowed()||out.length()>512)out=String("{\"ok\":false,\"seq\":")+num+",\"message\":\"Слишком длинный ответ\"}";
  if(!disconnected && state==Linked)response->setValue((const uint8_t*)out.c_str(),out.length());
}
// Never call Wi-Fi, cloud APIs or persistent storage on the BLE host task.
void tick(){
  if(state==Off||state==Failed)return;
  if(state==Closing||disconnected||millis()-started>300000){end();return;}
  if(state==Starting){
    if(millis()-started<900)return;
    if(busy || wifiSetup::scanning || wifiSetup::until || !begin())end(true);
  }
  if(state==Linked && mailbox && uxQueueMessagesWaiting(mailbox)){
    Message msg={};
    if(xQueueReceive(mailbox,&msg,0))process(msg);
    mbedtls_platform_zeroize(&msg,sizeof(msg));
  }
}
}
