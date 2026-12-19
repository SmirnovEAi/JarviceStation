#pragma once
#include "vpn_profile.h"

namespace vless {
enum Result { Compatible, Reality, Vision, Transport, Security, Invalid, End };
struct Report {
  unsigned n[End]={};
  void add(Result r){++n[r];}
  unsigned skipped()const{return n[Reality]+n[Vision]+n[Transport]+n[Security]+n[Invalid];}
};
inline int hex(char ch){
  if(ch>='0'&&ch<='9')return ch-'0';
  if(ch>='A'&&ch<='F')return ch-'A'+10;
  if(ch>='a'&&ch<='f')return ch-'a'+10;
  return -1;
}
inline bool uuid(const char *s,uint8_t *id){
  size_t n=strlen(s);
  if(n!=36&&n!=32)return false;
  unsigned k=0;
  for(unsigned i=0;i<n;i++){
    if(n==36 && (i==8||i==13||i==18||i==23)){
      if(s[i]!='-')return false;
      continue;
    }
    int v=hex(s[i]);if(v<0)return false;
    if(k%2)id[k/2]|=v;else id[k/2]=v<<4;
    ++k;
  }
  return k==32;
}
// One validated transport. Never fall back to cleartext, skip verification,
// or treat REALITY/Vision and TCP+TLS as interchangeable.
inline Result parse(char *s,subscription::Profile& p){
  using namespace subscription;
  if(strncmp(s,"vless://",8))return Invalid;
  s+=8;s[strcspn(s,"#")]=0;
  char *id=strsep(&s,"@");
  if(!s||!unescape(id)||!uuid(id,p.uuid))return Invalid;
  char *host=strsep(&s,"?");
  if(!s||!endpoint(p,host))return Invalid;
  const char *type=nullptr,*security=nullptr,*sni=nullptr,*flow=nullptr;
  bool tlsOK=true,transportOK=true;
  char *pair;
  while((pair=strsep(&s,"&"))){
    char *key=strsep(&pair,"=");
    if(!pair||!*key||!unescape(pair))return Invalid;
    const char **slot=nullptr;
    if(!strcasecmp(key,"type"))slot=&type;
    else if(!strcasecmp(key,"security"))slot=&security;
    else if(!strcasecmp(key,"sni"))slot=&sni;
    else if(!strcasecmp(key,"flow"))slot=&flow;
    else if(!strcasecmp(key,"encryption") || !strcasecmp(key,"headerType")){
      if(*pair && strcmp(pair,"none"))transportOK=false;
    }else if(!strcasecmp(key,"allowInsecure")||!strcasecmp(key,"insecure")){
      if(strcmp(pair,"0")&&strcasecmp(pair,"false"))tlsOK=false;
    }else if(!strcasecmp(key,"alpn")){
      if(*pair && !strstr(pair,"http/1.1"))transportOK=false;
    }else if(!strcasecmp(key,"fp")||!strcasecmp(key,"remarks")){
      // Only the device's native TLS implementation is used.
    }else if(*pair)transportOK=false;
    if(slot){if(*slot)return Invalid;*slot=pair;}
  }
  if(security && !strcasecmp(security,"reality"))return Reality;
  if(flow && *flow && strcmp(flow,"none"))return Vision;
  if(!tlsOK || !security || strcasecmp(security,"tls"))return Security;
  if(!transportOK||(type&&strcmp(type,"tcp")&&strcmp(type,"raw")))return Transport;
  if(!sni||!*sni)sni=p.host;
  size_t len=strlen(sni);
  if(!hostname(sni,len) || strspn(sni,".0123456789")==len)return Invalid;
  memcpy(p.serverName,sni,len+1);
  return Compatible;
}
inline size_t request(uint8_t *out,size_t cap,const uint8_t *id,const char *target){
  size_t n=strlen(target);
  if(!n||n>255||cap<23+n)return 0;
  out[0]=0;memcpy(out+1,id,16);out[17]=0;
  out[18]=1;out[19]=1;out[20]=187; // TCP, port 443 in network order
  out[21]=2;out[22]=uint8_t(n);memcpy(out+23,target,n);
  return n+23;
}
struct Reply {
  unsigned consumed=0,left=0;
  bool done()const{return consumed>=2 && !left;}
  bool accept(uint8_t b){
    if(done()||(!consumed&&b!=0))return false;
    if(consumed==1)left=b;
    if(consumed>=2)--left;
    ++consumed;return true;
  }
};
}
