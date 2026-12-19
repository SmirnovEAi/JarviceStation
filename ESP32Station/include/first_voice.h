#pragma once
#include <stdint.h>
// Report age at the sender, not its wall clock. millis() wrap is intentional.
struct VoiceRace {
  struct Entry {
    uint32_t clip=0, onset=0, last=0, length=0;
    bool handled=false;
  };
  Entry list[48];
  uint32_t ignoreSince=0;
  bool suppressed=false;
  void offer(int source,uint32_t clip,uint32_t age,uint32_t length,uint32_t now){
    if(source<0 || source>=48 || !clip || age>18000 || length>160000 || (length&1))return;
    auto &e=list[source];uint32_t onset=now-age;
    if(suppressed && uint32_t(now-ignoreSince)>20000)suppressed=false;
    if(suppressed && int32_t(onset-ignoreSince)<600)return;
    if(e.clip!=clip){
      if(e.clip && int32_t(onset-e.onset)<0 && now-e.last<18000)return;
      e=Entry();e.clip=clip;e.onset=onset;
    }
    if(e.handled)return;
    if(int32_t(onset-e.onset)<0)e.onset=onset;
    e.last=now;if(length>=6400)e.length=length;
  }
  int pick(uint32_t now) const {
    int first=-1;
    for(int i=0;i<48;i++){
      auto &e=list[i];
      if(!e.clip || e.handled || now-e.last>3800 || now-e.onset>18000 ||
         (!e.length && now-e.onset>11500))continue;
      if(first<0 || int32_t(e.onset-list[first].onset)<0)first=i;
    }
    return first>=0 && list[first].length && now-list[first].onset>=750 ? first:-1;
  }
  void accepted(uint32_t now){
    for(auto &e:list)e.handled=true;
    suppressed=true;ignoreSince=now;
  }
};
