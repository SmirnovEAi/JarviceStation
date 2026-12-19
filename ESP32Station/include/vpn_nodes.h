#pragma once
#include "vpn_profile.h"
#include "commands.h"
#include "vless.h"

namespace subscription {
constexpr unsigned maxNodes=32;
constexpr int noPing=65535;
inline bool code(const char *s){
  return s && s[0]>='A' && s[0]<='Z' && s[1]>='A' && s[1]<='Z' && !s[2];
}
inline bool accepts(const char *codes,const char *filter,unsigned i){
  return i<strlen(codes)/2 && (!*filter || (code(filter)&&!strncmp(codes+2*i,filter,2)));
}
inline bool includes(const char *codes,const char *filter){
  if(!*filter)return true;
  for(unsigned i=0;i<strlen(codes)/2;i++)if(accepts(codes,filter,i))return true;
  return false;
}
inline int flag(const unsigned char* s){
  return s[0]==0xf0 && s[1]==0x9f && s[2]==0x87 && s[3]>=0xa6 && s[3]<=0xbf ? s[3]-0xa6+'A' : 0;
}
// Keep only two-letter location codes. Provider labels can contain account data.
inline void country(const char* src,char *cc){
  strcpy(cc,"XX");
  if(!src)return;
  char copy[193]={};
  size_t n=strcspn(src,"\r\n");
  if(n>=sizeof(copy))n=sizeof(copy)-1;
  memcpy(copy,src,n);
  for(char* t=copy;*t;t++)if(*t=='+')*t=' ';
  if(!unescape(copy,true))return;
  for(auto t=(const unsigned char*)copy;*t;t++){
    int a=flag(t);if(a && flag(t+4)){cc[0]=a;cc[1]=flag(t+4);return;}
  }
  auto lower=commands::lower(trim(copy));
  const char *s=lower.c_str();s+=strspn(s,"[({ -_|");
  if(s[0]>='a'&&s[0]<='z'&&s[1]>='a'&&s[1]<='z'&&
     (!s[2]||strchr(" -_/|)]}.:#0123456789",s[2]))){
    cc[0]=s[0]-32;cc[1]=s[1]-32;
    if(!strcmp(cc,"UK"))strcpy(cc,"GB");
    return;
  }
  static const char* const names[]={
    "DEгермания","DEgermany","NLнидерланды","NLnetherlands","NLголландия","FIфинляндия","FIfinland",
    "FRфранция","FRfrance","GBвеликобритания","GBанглия","GBunited kingdom","USсша","USunited states",
    "RUроссия","RUrussia","PLпольша","PLpoland","TRтурция","TRturkey","SEшвеция","SEsweden",
    "KZказахстан","KZkazakhstan","LVлатвия","LVlatvia","EEэстония","EEestonia","LTлитва","LTlithuania",
    "CHшвейцария","CHswitzerland","CZчехия","CZczech","CAканада","CAcanada","JPяпония","JPjapan",
    "ITиталия","ITitaly","ESиспания","ESspain","ATавстрия","ATaustria","NOнорвегия","NOnorway",
    "AEоаэ","AMармения","GEгрузия","ROрумыния","SGсингапур","HKгонконг","KRкорея","ILизраиль"
  };
  for(auto x:names)if(strstr(s,x+2)){memcpy(cc,x,2);return;}
}
struct Sample {
  uint32_t ip=0;
  uint16_t ms[3]={};
  unsigned received=0;
  int score()const{
    if(!received)return noPing;
    if(received==1)return ms[0];
    if(received==2)return (unsigned(ms[0])+ms[1]+1)/2;
    return ms[0]+ms[1]+ms[2]-std::min(ms[0],std::min(ms[1],ms[2]))-std::max(ms[0],std::max(ms[1],ms[2]));
  }
};
inline int nextBest(const Sample *all,unsigned count,uint32_t tried){
  int best=-1;
  for(unsigned i=0;i<count && i<maxNodes;i++){
    if(!all[i].ip || (tried&(1u<<i)))continue;
    if(best<0 || all[i].score()<all[best].score() ||
       (all[i].score()==all[best].score() && all[i].received>all[best].received))best=i;
  }
  return best;
}
enum ReadResult { Parsed,Empty,Unsupported,WebPage,TooMany,WriteError,BadProfile };
template<class Store> ReadResult catalog(char* raw,Store save,vless::Report *report=nullptr){
  char* s=trim(raw);
  if(!*s)return Empty;
  if(*s=='<')return WebPage;
  if(*s!='['&&*s!='{'&&!strstr(s,"://")&&!strstr(s,"[Interface]")){
    if(!decode(s))return BadProfile;
    s=trim(s);
  }
  if(*s=='<')return WebPage;
  const bool ini=strstr(s,"[Interface]")!=nullptr && !strstr(s,"://");
  const bool xray=strstr(s,"vless")||strstr(s,"vmess")||strstr(s,"trojan")||strstr(s,"reality");
  unsigned count=0;bool invalid=false;
  while(s&&*s){
    char *item;const char *label=nullptr;
    if(ini){
      item=s;char *first=strstr(item,"[Interface]");
      if(!first)return BadProfile;
      s=strstr(first+11,"[Interface]");
      if(s){char *line=s;while(line>item && line[-1]!='\n')--line;
        if(line<=item)return BadProfile;
        if(line>item+1){
          char *prev=line-1;while(prev>item && prev[-1]!='\n')prev--;
          if(!strncasecmp(prev,"# Name",6))line=prev;
        }
        if(line<=item)return BadProfile;
        line[-1]=0;s=line;
      }
      if(const char *name=strstr(item,"# Name")){
        if((name=strchr(name,'=')))label=name+1;
      }
    }else{
      item=trim(strsep(&s,"\n"));
      if(strncmp(item,"wireguard://",12) && strncmp(item,"wg://",5) && strncmp(item,"vless://",8))continue;
      char *hash=strchr(item,'#');if(hash)label=hash+1;
    }
    char cc[3];country(label,cc);
    Profile p;
    if(strlen(item)>maxProfile){invalid=true;continue;}
    if(!strncmp(item,"vless://",8)){
      auto reason=vless::parse(item,p);
      if(report)report->add(reason);
      if(reason!=vless::Compatible)continue;
    }else if(!parse(item,p)){invalid=true;continue;}
    if(count>=maxNodes)return TooMany;
    if(!save(count,p,cc))return WriteError;
    count++;
  }
  return count?Parsed:invalid?BadProfile:xray?Unsupported:Empty;
}
}
