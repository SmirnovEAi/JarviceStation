#pragma once
#include "vpn_nodes.h"
#include <lwip/inet_chksum.h>
#include <lwip/prot/icmp.h>
#include <esp_timer.h>
namespace tunnel {
using subscription::Sample;
using subscription::maxNodes;
int16_t pingMs[maxNodes]={};

const char* locations(){
  const char* s=prefs::values["vpnCodes"]|"";
  return *s?s:(has("vpnProfile")?"XX":"");
}
const char* region(){return prefs::values["vpnRegion"]|"";}
unsigned nodes(){return std::min(size_t(maxNodes),strlen(locations())/2);}
bool bank(){return prefs::values["vpnBank"]==true;}
const char* bankFile(bool b){return b?"/nodes1.dat":"/nodes0.dat";}
// Profiles are sealed separately to keep memory bounded while reading a list.
struct Sealed {
  uint8_t nonce[12];
  subscription::Profile data;
  uint8_t tag[16];
  ~Sealed(){mbedtls_platform_zeroize(this,sizeof(*this));}
  bool crypt(bool b,unsigned i,bool write,bool legacy=false){
    char context[48];
    snprintf(context,sizeof(context),legacy?"JarviceStation/WG/v1/%u/%u":"JarviceStation/VPN/v2/%u/%u",unsigned(b),i);
    size_t len=legacy?sizeof(subscription::WireGuardProfile):sizeof(data);
    bool ok=prefs::crypt((uint8_t*)this,len,context,write);
    if(legacy)memset((uint8_t*)&data+len,0,sizeof(data)-len);
    return ok;
  }
  bool load(unsigned i){
    if(i>=nodes())return false;
    if(has("vpnProfile")){
      String old=prefs::get("vpnProfile");
      return i==0 && old.length() && subscription::parse(old.begin(),data);
    }
    File f=LittleFS.open(bankFile(bank()),"r");
    if(!f)return false;
    bool legacy=!has("vpnKinds");
    size_t record=legacy?sizeof(subscription::WireGuardProfile)+28:sizeof(*this);
    return f.size()==record*nodes() && f.seek(i*record) &&
      f.read((uint8_t*)this,record)==record && crypt(bank(),i,false,legacy);
  }
};
static_assert(sizeof(subscription::WireGuardProfile)==286,"Original WireGuard layout");
static_assert(sizeof(Sealed)==sizeof(subscription::Profile)+28,"VPN record layout");
bool writeNode(File& file,unsigned i,const subscription::Profile& p){
  Sealed r;
  esp_fill_random(r.nonce,12);r.data=p;
  return r.crypt(!bank(),i,true) && file.write((uint8_t*)&r,sizeof(r))==sizeof(r);
}
bool verifyBank(unsigned count){
  File f=LittleFS.open(bankFile(!bank()),"r");
  if(!f || !count || f.size()!=count*sizeof(Sealed))return false;
  for(unsigned i=0;i<count;i++){
    Sealed r;
    if(f.read((uint8_t*)&r,sizeof(r))!=sizeof(r)||!r.crypt(!bank(),i,false))return false;
  }
  return true;
}
struct Probe {
  icmp_echo_hdr echo;
  uint32_t token;
};
bool validHost(uint32_t ip){
  uint32_t x=ntohl(ip);
  return (x>>24)!=0 && (x>>24)!=127 && (x>>24)<224 && (x>>16)!=0xa9fe &&
    ip!=uint32_t(WiFi.localIP()) && ip!=uint32_t(WiFi.broadcastIP());
}
// Probe only parsed VPN peers, over the station's normal Wi-Fi route.
// Issue all probes in a round before waiting so a silent host costs one timeout.
void pingRound(int sock,Sample *all,unsigned count,unsigned round){
  uint32_t sent[maxNodes]={};
  uint32_t token=esp_random();
  uint16_t id=esp_random();
  int waiting=0;
  for(unsigned i=0;i<count;i++){
    if(!all[i].ip)continue;
    Probe q={};q.echo.type=ICMP_ECHO;q.echo.id=id;q.echo.seqno=htons(round*maxNodes+i);
    q.token=token;q.echo.chksum=inet_chksum(&q,sizeof(q));
    sockaddr_in dst={};dst.sin_family=AF_INET;dst.sin_addr.s_addr=all[i].ip;
    uint32_t now=micros();
    if(sendto(sock,&q,sizeof(q),0,(sockaddr*)&dst,sizeof(dst))==sizeof(q)){
      sent[i]=now?now:1;waiting++;
    }
  }
  const auto began=millis();
  while(waiting && !cancelled && millis()-began<800){
    uint8_t packet[96];sockaddr_in src={};socklen_t size=sizeof(src);
    int n=recvfrom(sock,packet,sizeof(packet),0,(sockaddr*)&src,&size);
    if(n<20 || packet[0]>>4!=4)continue;
    int offset=(packet[0]&15)*4;
    if(offset<20 || n!=int(offset+sizeof(Probe)))continue;
    Probe r;memcpy(&r,packet+offset,sizeof(r));
    if(r.echo.type!=ICMP_ER || r.echo.code || r.echo.id!=id || r.token!=token || inet_chksum(&r,sizeof(r)))continue;
    unsigned i=ntohs(r.echo.seqno)-round*maxNodes;
    if(i>=count || !sent[i] || src.sin_addr.s_addr!=all[i].ip)continue;
    auto& a=all[i];a.ms[a.received++]=std::max(1u,unsigned((micros()-sent[i]+500)/1000));
    sent[i]=0;waiting--;
  }
}
bool measure(Sample* all,const char *filter){
  unsigned count=nodes();const char* codes=locations();
  for(unsigned i=0;i<count && !cancelled;i++){
    if(!subscription::accepts(codes,filter,i))continue;
    Sealed r;
    if(!r.load(i))return false;
    IPAddress addr;
    if((addr.fromString(r.data.host)||WiFi.hostByName(r.data.host,addr)) && validHost(addr))all[i].ip=addr;
  }
  int sock=socket(AF_INET,SOCK_RAW,IPPROTO_ICMP);
  if(sock>=0){
    timeval tv={0,90000};
    if(!setsockopt(sock,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv))){
      for(unsigned round=0;round<3&&!cancelled;round++){
        if(round)delay(100);
        pingRound(sock,all,count,round);
      }
    }
    close(sock);
  }
  if(cancelled)return false;
  xSemaphoreTake(guard,portMAX_DELAY);
  for(unsigned i=0;i<count;i++){
    int score=all[i].score();
    pingMs[i]=!subscription::accepts(codes,filter,i)?0:score==subscription::noPing?-1:score;
  }
  xSemaphoreGive(guard);
  return true;
}
}
