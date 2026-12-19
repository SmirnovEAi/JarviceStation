#pragma once
#include "accounts.h"
#include <mbedtls/platform_util.h>
namespace profile {
constexpr size_t maxBody=18432;
const char domain[]="JarviceStation/C3/standalone/chat/v2";
const char file[]="/session.cfg",stage[]="/session.tmp";
const char oldFile[]="/chatgpt.cfg",oldDomain[]="JarviceStation/C3/oauth/v1";
std::atomic<bool> connected(false),loggedOut(false);
bool legacy=false,damaged=false;
String host;
struct Record {
  prefs::Ptr bytes;
  size_t size=0;
  DynamicJsonDocument doc{2400};
  ~Record(){if(bytes)mbedtls_platform_zeroize(bytes.get(),size+1);}
  bool load(const char *name=file,const uint8_t *former=nullptr){
    File f=LittleFS.open(name,"r");
    if(!f||f.size()<=28||f.size()>(former?24576:maxBody+28))return false;
    size=f.size();bytes.reset(new(std::nothrow) uint8_t[size+1]);if(!bytes)return false;
    if(f.read(bytes.get(),size)!=size)return false;f.close();
    if(former){
      size_t n=0;
      if(mbedtls_base64_decode(bytes.get(),size,&n,bytes.get(),size)||n<=28)return false;
      size=n;
    }
    if(!prefs::crypt(bytes.get(),size-28,former?oldDomain:domain,false,former))return false;
    bytes[size-16]=0;
    return !deserializeJson(doc,(char*)bytes.get()+12,size-28) && doc.is<JsonObject>();
  }
  String get(const char *key)const{return doc[key]|"";}
  bool allowed()const{
    bool direct=false,invoke=false;
    for(auto s:doc["scopes"].as<JsonArrayConst>()){
      if(s=="chatgpt.tokens.use.direct")direct=true;
      if(s=="resource.invoke")invoke=true;
    }
    const char* access=doc["access_token"]|"";
    return direct && invoke && accounts::clientOK(doc["client_id"]|"") && get("subject").length()
      && accounts::safeToken(access) && doc["expires"].as<double>()>0;
  }
};
bool put(JsonDocument& doc) {
  if(!prefs::mounted || doc.overflowed())return false;
  size_t n=measureJson(doc);if(!n || n>maxBody)return false;
  prefs::Ptr b(new(std::nothrow) uint8_t[n+28]);if(!b)return false;
  esp_fill_random(b.get(),12);
  if(serializeJson(doc,b.get()+12,n)!=n || !prefs::crypt(b.get(),n,domain,true))return false;
  File f=LittleFS.open(stage,"w");
  if(!f||f.write(b.get(),n+28)!=n+28)return false;
  f.close();b.reset();
  Record check;
  if(!check.load(stage)||check.doc.as<JsonVariant>()!=doc.as<JsonVariant>() || !LittleFS.rename(stage,file))return false;
  connected=check.allowed();loggedOut=check.doc["loggedOut"]==true;return true;
}
String makeHost(){
  uint8_t b[16];esp_fill_random(b,sizeof(b));b[6]=(b[6]&15)|64;b[8]=(b[8]&63)|128;
  String s="urn:uuid:";
  for(int i=0;i<16;i++){if(i==4||i==6||i==8||i==10)s+='-';char part[3];snprintf(part,3,"%02x",b[i]);s+=part;}
  return s;
}
void begin(){
  if(!prefs::mounted)return;
  legacy=LittleFS.exists(oldFile);
  if(LittleFS.exists(file)){
    Record r;if(!r.load()){damaged=true;return;}
    connected=r.allowed();host=r.get("host");if(r.doc["loggedOut"]==true)legacy=false;
  }else{
    StaticJsonDocument<220> first;String id=makeHost();first["host"]=id;
    if(put(first))host=id;
  }
}
// One-time, authenticated USB-only migration. Neither the source key nor the
// legacy account is sent to the browser or stored in the new firmware image.
bool migrate(uint8_t *key) {
  if(damaged||connected||!legacy||!host.length())return false;
  Record previous,old;
  if(!previous.load() || previous.doc["loggedOut"]==true || !old.load(oldFile,key) || !old.allowed())return false;
  old.doc["host"]=host;old.doc["expires"]=uint32_t(old.doc["expires"].as<double>());
  return put(old.doc) && connected;
}
}
