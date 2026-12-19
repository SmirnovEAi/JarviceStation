#pragma once
#include <mbedtls/base64.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include <LittleFS.h>

// Read the original CFG record without modifying it. The ChatGPT host vault remains separate.
namespace prefs {
const char legacy[]="SmartBoard USB configuration v1", label[]="JarviceStation stand-alone v1";
const char file[]="/station.cfg", staged[]="/station.tmp";
DynamicJsonDocument values(8500);
bool mounted=false;
using Ptr=std::unique_ptr<unsigned char[]>;
inline String b64(const uint8_t* bytes,size_t size) {
  size_t len=4*((size+2)/3)+1;
  Ptr buf(new(std::nothrow) uint8_t[len]);
  if(!buf || mbedtls_base64_encode(buf.get(),len,&len,bytes,size)) return "";
  return String((char*)buf.get(),len);
}
inline bool crypt(uint8_t *data, size_t size, const char *domain,bool seal,const uint8_t *importKey=nullptr) {
  uint8_t key[32];
  // Arduino-ESP32 2.x omits mbedtls_hkdf. RFC 5869 SHA-256, one output block.
  uint8_t salt[32]={}, prk[32];
  const auto *sha=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  int err=mbedtls_md_hmac(sha,salt,32,(const uint8_t*)BOARD_KEY,strlen(BOARD_KEY),prk);
  String info=String(domain)+char(1);
  if(!err)err=mbedtls_md_hmac(sha,prk,32,(const uint8_t*)info.c_str(),info.length(),key);
  if(importKey && !seal)memcpy(key,importKey,32);
  memset(prk,0,sizeof(prk));
  mbedtls_gcm_context g; mbedtls_gcm_init(&g);
  if (!err) err=mbedtls_gcm_setkey(&g,MBEDTLS_CIPHER_ID_AES,key,256);
  auto body=data+12;
  if(!err && seal) err=mbedtls_gcm_crypt_and_tag(&g,MBEDTLS_GCM_ENCRYPT,size,data,12,
    (uint8_t*)domain,strlen(domain),body,body,16,body+size);
  if(!err && !seal) {
    Ptr plain(new(std::nothrow) uint8_t[size]);
    if(!plain) err=-1;
    else {
      err=mbedtls_gcm_auth_decrypt(&g,size,data,12,(uint8_t*)domain,strlen(domain),body+size,16,body,plain.get());
      if(!err) memcpy(body,plain.get(),size);
    }
  }
  mbedtls_gcm_free(&g); memset(key,0,sizeof(key)); return !err;
}
inline bool read(const char *path,const char *domain,JsonDocument& doc,bool import=false) {
  File f=LittleFS.open(path,"r");
  if(!f || f.size()>12288 || f.size()<40) return false;
  String record=f.readString(); f.close();
  Ptr buf(new(std::nothrow) uint8_t[record.length()+1]);
  size_t size=0;
  if (!buf || mbedtls_base64_decode(buf.get(),record.length(),&size,(uint8_t*)record.c_str(),record.length())
      || size<29 || !crypt(buf.get(),size-28,domain,false)) return false;
  const char *s=(const char*)buf.get()+12;
  if(import) {
    StaticJsonDocument<256> filter;
    filter["access_token"]=true;filter["client_id"]=true;filter["client_secret"]=true;filter["environment"]=true;
    return !deserializeJson(doc,s,size-28,DeserializationOption::Filter(filter));
  }
  return !deserializeJson(doc,s,size-28);
}
inline String get(const char *key) {return String(values[key] | "");}
inline void begin() {
  mounted=LittleFS.begin(false);
  if(!mounted) return;
  if (LittleFS.exists(file) && !read(file,label,values)) {
    values.clear(); mounted=false; return;
  }
  DynamicJsonDocument old(6200);
  if(LittleFS.exists("/dashboard.cfg") && read("/dashboard.cfg",legacy,old,true)) {
    if(!values.containsKey("music") && old["access_token"].is<const char*>())
      values["music"]=old["access_token"];
    if(!values.containsKey("YANDEX_CLIENT_ID") && old["client_id"].is<const char*>())values["YANDEX_CLIENT_ID"]=old["client_id"];
    if(!values.containsKey("YANDEX_CLIENT_SECRET") && old["client_secret"].is<const char*>())values["YANDEX_CLIENT_SECRET"]=old["client_secret"];
    for(auto pair: old["environment"].as<JsonObject>())
      if(!values.containsKey(pair.key().c_str())) values[String(pair.key().c_str())]=pair.value();
  }
}
inline bool save(JsonDocument& next) {
  if(!mounted || next.overflowed()) return false;
  size_t n=measureJson(next);
  if (n<2 || n>8000) return false;
  Ptr data(new(std::nothrow) uint8_t[n+28]);
  if(!data) return false;
  esp_fill_random(data.get(),12);
  if(serializeJson(next,data.get()+12,n)!=n || !crypt(data.get(),n,label,true)) return false;
  String encoded=b64(data.get(),n+28);
  if(!encoded.length()) return false;
  File f=LittleFS.open(staged,"w");
  if(!f || f.print(encoded)!=encoded.length()) return false;
  f.close();data.reset();encoded=String();
  DynamicJsonDocument check(std::min(size_t(8500),next.memoryUsage()+512));
  if(!read(staged,label,check) || check.as<JsonVariant>()!=next.as<JsonVariant>()
      || !LittleFS.rename(staged,file)) return false;
  values=std::move(check); return true;
}
}
