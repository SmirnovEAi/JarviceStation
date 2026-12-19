#pragma once
#include "first_voice.h"
#include <lwip/sockets.h>
#include <esp_timer.h>
#include <mbedtls/gcm.h>
namespace links {
constexpr int clients=6,ports=8;
constexpr int capacity=16384;
struct Endpoint {String id,label;char type=0;bool active=false;};
struct Host {
  String id,name,note,connect;
  Endpoint dev[ports];
  uint32_t seen=0,cursor=0,attempt=0,frames=0,played=0,invited=0;
  uint64_t seq=0;
  bool udp=false,usb=false,listening=false,hearing=false,inputError=false;
  sockaddr_in target={};
  bool alive()const{return id.length() && seen && millis()-seen<16000;}
  bool plays()const{
    if(alive())for(auto &p:dev)if(p.type=='o' && p.active)return true;
    return false;
  }
};
Host nodes[clients];
VoiceRace race;
String winner;
int source=-1;
uint32_t current=0,total=0,offset=0,received=0;
uint8_t packet[2048];
bool selected(const String& key){
  for(JsonVariant item:prefs::values["routes"].as<JsonArray>())if(key==item.as<const char*>())return true;
  return false;
}
bool valid(const String& id){
  return id.length()>=4 && id.length()<=14 && strspn(id.c_str(),"0123456789abcdef")==id.length();
}
String change(JsonDocument& d){
  String host=d["node"]|"",device=d["device"]|"";
  for(auto &n:nodes)if(n.alive() && n.id==host){
    for(auto &p:n.dev)if(p.type && p.id==device){
      if(p.type=='b'){
        if(!n.udp&&!n.usb)return "Bluetooth подключается в системе.";
        if(n.connect.length())return "Подключение уже выполняется.";
        n.connect=p.id;n.attempt=millis();return "";
      }
      if(p.type=='c')return "Уже подключено.";
      if(!d["enable"].is<bool>())return "Проверьте выбор.";
      bool enable=d["enable"];
      if(p.type=='i' && enable && !speechAccess::configured())return "Сначала задайте ключ SpeechKit в «Интеграции».";
      if(p.active==enable)return "";
      String key=n.id+"."+p.id;
      size_t need=std::min(size_t(8500),prefs::values.memoryUsage()+JSON_ARRAY_SIZE(48)+128);
      DynamicJsonDocument next(need);
      if(!next.set(prefs::values))return "Не хватает памяти для изменения.";
      JsonArray routes=next.createNestedArray("routes");
      for(JsonVariant v:prefs::values["routes"].as<JsonArray>())if(key!=v.as<const char*>())routes.add(v);
      if(enable)routes.add(key);
      if(routes.size()>48 || !prefs::save(next))return "Не удалось сохранить выбор.";
      p.active=enable;
      if(p.type=='i')race.list[(&n-nodes)*ports+(&p-n.dev)]=VoiceRace::Entry();
      return "";
    }
  }
  return "Обновите список устройств.";
}
// A visitor has no audio permissions. A request only shows a prompt on its screen.
String invite(JsonDocument& d){
  String target=d["node"]|"";
  for(auto &n:nodes)if(n.alive()&&!n.udp&&!n.usb&&n.id==target){
    n.invited=d["dismiss"]==true?0:millis();
    return "";
  }
  return "Откройте сайт на выбранном устройстве.";
}
void status(JsonDocument& d) {
  d["winner"]=winner;
  auto rows=d.createNestedArray("nodes");
  for(auto &n:nodes)if(n.alive()){
    auto h=rows.createNestedObject();h["id"]=n.id;h["name"]=n.name;
    h["browser"]=!n.udp&&!n.usb;
    if(n.usb)h["usb"]=true;
    if(n.listening)h["listening"]=true;
    if(n.hearing)h["hearing"]=true;
    if(n.inputError)h["inputError"]=true;
    if(n.invited && millis()-n.invited<45000)h["invited"]=true;
    h["note"]=n.note;h["frames"]=n.frames;h["played"]=n.played;h["connecting"]=n.connect;
    auto list=h.createNestedArray("dev");
    for(auto &p:n.dev)if(p.type){
      auto a=list.createNestedArray();a.add(p.id);a.add(p.label);a.add(String(p.type));a.add(p.active);
    }
  }
}
// One audio producer. Every browser has its own read cursor.
struct AudioRing {
  // Wi-Fi/TLS may leave plenty of free RAM without a contiguous 16 KiB block.
  static constexpr size_t block=2048;
  prefs::Ptr pages[capacity/block];
  bool ready=false;
  void reset(){
    for(auto &page:pages)page.reset();
    ready=false;
  }
  bool allocate(){
    if(!ready)for(auto &page:pages){
      page.reset(new(std::nothrow) uint8_t[block]);
      if(!page){reset();return false;}
    }
    return ready=true;
  }
  uint8_t &operator[](size_t index){return pages[index/block][index%block];}
  explicit operator bool()const{return ready;}
} ring;
uint32_t written=0,lastOutput=0;
int sock=-1;
uint8_t challenge[8],replyContext[9];
bool sendTo(const sockaddr_in& target,const uint8_t* data,size_t size){
  if(size>1350 || sock<0)return false;
  uint8_t out[1380];
  esp_fill_random(out,12);
  mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
  int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,audioKey,256);
  if(!rc)rc=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,size,out,12,replyContext,9,data,out+12,16,out+12+size);
  mbedtls_gcm_free(&ctx);
  return !rc && sendto(sock,out,size+28,MSG_DONTWAIT,(sockaddr*)&target,sizeof(target))==int(size+28);
}
uint32_t frame=0;
uint8_t burst[1029];
size_t fill=0;
void flushBurst(){
  if(!fill)return;
  burst[0]='P';memcpy(burst+1,&frame,4);frame++;
  sockaddr_in dest[clients];int count=0;
  if(xSemaphoreTake(guard,pdMS_TO_TICKS(8))==pdTRUE){
    for(auto &n:nodes)if(n.udp && n.plays())dest[count++]=n.target;
    xSemaphoreGive(guard);
  }
  for(int i=0;i<count;i++)sendTo(dest[i],burst,fill+5);
  fill=0;
}
void publish(const int16_t* stereo,size_t samples){
  // 44.1 kHz stereo -> 22.05 kHz mono, little endian.
  uint8_t out[256];size_t length=0;
  for(size_t i=0;i+3<samples;i+=4){
    int v=(int(stereo[i])+stereo[i+1]+stereo[i+2]+stereo[i+3])/4;
    out[length++]=v&255;out[length++]=uint16_t(v)>>8;
  }
  if(!length)return;
  if(fill+length>1024)flushBurst();
  memcpy(burst+5+fill,out,length);fill+=length;
  if(fill==1024)flushBurst();
  if(xSemaphoreTake(guard,pdMS_TO_TICKS(5))!=pdTRUE)return;
  bool web=false;
  for(auto &n:nodes)if(!n.udp && n.plays())web=true;
  if(web && !ring)ring.allocate();
  if(web && ring){
    for(unsigned i=0;i<length;i++)ring[(written+i)%capacity]=out[i];
    written+=length;lastOutput=millis();
  }
  xSemaphoreGive(guard);

}
void syncRing(){
  bool needed=false;
  for(auto &n:nodes)if(!n.udp && n.plays())needed=true;

  if((!needed || (!busy && millis()-lastOutput>15000)) && ring){ring.reset();written=0;for(auto &n:nodes)n.cursor=0;}
}
String clipped(const char *s,size_t limit){
  if(strlen(s)<=limit)return String(s);
  while(limit && (uint8_t(s[limit])&0xc0)==0x80)--limit;
  return String(s).substring(0,limit);
}
String exchange(JsonDocument& d,const sockaddr_in *from,bool usb=false){
  String id=d["id"]|"";if(!valid(id))return "";
  int index=-1,empty=-1;
  uint32_t now=millis();
  for(int i=0;i<clients;i++){
    if(nodes[i].id==id){index=i;break;}
    if(!nodes[i].alive() && empty<0 && (source<0 || source/ports!=i))empty=i;
  }
  if(index<0){
    if(empty<0)return "";
    index=empty;nodes[index]=Host();nodes[index].id=id;nodes[index].udp=from!=nullptr;nodes[index].usb=usb;
    nodes[index].cursor=written;
    for(int j=0;j<ports;j++)race.list[index*ports+j]=VoiceRace::Entry();
  }
  Host &n=nodes[index];
  // The same native audio client can move between cable and LAN. A browser
  // cannot claim a native client's routes by copying its ID.
  if((n.udp||n.usb)!=(from!=nullptr||usb) && n.alive())return "";
  if(from){
    uint64_t seq=d["seq"]|uint64_t(0);
    if(!seq || seq<=n.seq)return "";
    n.target=*from;n.seq=seq;
    n.frames=d["frames"]|n.frames;n.played=d["played"]|n.played;
  }
  if(!n.alive() || n.usb!=usb || n.udp!=(from!=nullptr)){n.cursor=written;n.invited=0;}
  n.usb=usb;n.udp=from!=nullptr;
  n.listening=d["listening"]==true;n.hearing=d["hearing"]==true;n.inputError=d["inputError"]==true;
  n.seen=now;
  if(n.connect.length() && (now-n.attempt>18000 || n.connect==(d["ack"]|"")))n.connect="";
  if(d["dev"].is<JsonArray>()){
    n.name=clipped(d["name"]|"",45);
    n.note=clipped(d["note"]|"",128);
    int j=0;
    for(JsonArray item:d["dev"].as<JsonArray>()){
      String device=item[0]|"",kind=item[2]|"";
      if(!valid(device)||kind.length()!=1||!strchr((from||usb)?"iobc":"io",kind[0]))continue;
      if(j==ports)break;
      auto &p=n.dev[j];
      if(p.id!=device || p.type!=kind[0])race.list[index*ports+j]=VoiceRace::Entry();
      p.id=device;p.label=clipped(item[1]|"",80);p.type=kind[0];
      p.active=(p.type=='i' || p.type=='o') && selected(id+"."+device);j++;
    }
    while(j<ports){n.dev[j]=Endpoint();race.list[index*ports+j]=VoiceRace::Entry();j++;}
    syncRing();
  }
  for(JsonArray v:d["voice"].as<JsonArray>()){
    for(int j=0;j<ports;j++)if(n.dev[j].active && n.dev[j].type=='i' && n.dev[j].id==(v[0]|""))
      race.offer(index*ports+j,v[1]|0u,v[2]|0u,v[3]|0u,now);
  }
  bool request=source>=0 && source/ports==index && current && offset<total;
  if(request && !received && (d["clip"]|0u)==current && (d["offset"]|~0u)==offset){
    const char *piece=d["data"]|"";
    size_t got=0;
    if(*piece && !mbedtls_base64_decode(packet,sizeof(packet),&got,(uint8_t*)piece,strlen(piece))
        && got && !(got&1) && got<=total-offset)received=got;
  }
  d.clear();d["ok"]=true;
  if(from)d["seq"]=n.seq;
  auto discard=d.createNestedArray("discard");
  for(int j=0;j<ports;j++){
    auto &e=race.list[index*ports+j];
    if(e.handled && e.clip && e.clip!=current)discard.add(e.clip);
  }
  auto selectedIds=d.createNestedArray("use");
  // Keep the route selection, but stop actual recording while STT cannot run.
  const bool canListen=speechAccess::available();
  for(auto &p:n.dev)if(p.active && (p.type!='i'||canListen))selectedIds.add(p.id);
  if(n.connect.length())d["connect"]=n.connect;
  d["pause"]=busy && source<0;
  if(request){d["take"]=current;d["offset"]=offset+received;d["mic"]=n.dev[source%ports].id;}
  if(!from && ring && n.plays() && written!=n.cursor){
    // Encode multiples of three until the last block. Avoid a second PCM copy.
    size_t limit=ESP.getMaxAllocHeap()>15000?6144:3072;
    if(written-n.cursor>capacity)n.cursor=written-limit;
    size_t count=std::min(limit,size_t(written-n.cursor));
    String ret=jsonString(d);ret.remove(ret.length()-1);
    while(count>=2 && !ret.reserve(ret.length()+4*((count+2)/3)+14))count=(count/2)&~1u;
    if(count>=2){
      ret+=",\"pcm\":\"";
      uint8_t input[384],encoded[513];
      for(size_t pos=0;pos<count;pos+=sizeof(input)){
        size_t bytes=std::min(sizeof(input),count-pos),used=0;
        for(size_t i=0;i<bytes;i++)input[i]=ring[(n.cursor+pos+i)%capacity];
        if(mbedtls_base64_encode(encoded,sizeof(encoded),&used,input,bytes))return jsonString(d);
        ret.concat((char*)encoded,used);
      }
      ret+="\"}";n.cursor+=count;return ret;
    }
  }else if(!n.plays())n.cursor=written;
  return jsonString(d);
}
void begin(){
  esp_fill_random(challenge,8);memcpy(replyContext,challenge,8);replyContext[8]=1;
  sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  sockaddr_in here={};here.sin_family=AF_INET;here.sin_port=htons(37951);
  if(sock>=0 && bind(sock,(sockaddr*)&here,sizeof(here))<0){close(sock);sock=-1;}
}
void tick(){
  static uint32_t checked=0;
  if(millis()-checked>2000 && xSemaphoreTake(guard,0)==pdTRUE){
    checked=millis();syncRing();xSemaphoreGive(guard);
  }
  if(sock<0)return;
  static uint8_t buf[1460],plain[1460];
  sockaddr_in from={};socklen_t len=sizeof(from);
  int size=recvfrom(sock,buf,sizeof(buf),MSG_DONTWAIT,(sockaddr*)&from,&len);
  if(size<=0 || WiFi.status()!=WL_CONNECTED || !uint32_t(WiFi.subnetMask()) ||
    ((from.sin_addr.s_addr^uint32_t(WiFi.localIP()))&uint32_t(WiFi.subnetMask())))return;
  if(size==8 && !memcmp(buf,"JARVICE?",8)){
    sendto(sock,challenge,8,MSG_DONTWAIT,(sockaddr*)&from,len);return;
  }
  if(size<=28 || size>=1460)return;
  size-=28;
  mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
  int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,audioKey,256);
  if(!rc)rc=mbedtls_gcm_auth_decrypt(&ctx,size,buf,12,challenge,8,buf+12+size,16,buf+12,plain);
  mbedtls_gcm_free(&ctx);if(rc)return;
  plain[size]=0;
  DynamicJsonDocument d(3000);
  if(deserializeJson(d,(char*)plain,size) || d["type"]!="node")return;
  if(xSemaphoreTake(guard,pdMS_TO_TICKS(30))!=pdTRUE)return;
  String out=exchange(d,&from);
  xSemaphoreGive(guard);
  if(out.length())sendTo(from,(const uint8_t*)out.c_str(),out.length());
}
bool prepare(){
  if(!speechAccess::available())return false;
  int id=race.pick(millis());if(id<0)return false;
  auto &node=nodes[id/ports];auto &dev=node.dev[id%ports];
  auto &clip=race.list[id];clip.handled=true;
  if(!node.alive()||!dev.active || dev.type!='i')return false;
  source=id;current=clip.clip;total=clip.length;offset=received=0;
  return true;
}
int pull(uint8_t *buf){
  uint32_t start=millis();
  while(!cancelled && millis()-start<4000){
    xSemaphoreTake(guard,portMAX_DELAY);
    int n=received;
    if(n){memcpy(buf,packet,n);offset+=n;received=0;}
    xSemaphoreGive(guard);
    if(n)return n;
    delay(3);
  }
  return -1;
}
void finish(bool validWake){
  xSemaphoreTake(guard,portMAX_DELAY);
  if(source>=0 && validWake){
    auto &n=nodes[source/ports];winner=n.name+" · "+n.dev[source%ports].label;
    race.accepted(millis());
  }
  source=-1;current=0;received=0;
  xSemaphoreGive(guard);
}
}
