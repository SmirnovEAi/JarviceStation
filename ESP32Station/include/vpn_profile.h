#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <cstdio>

namespace subscription {
constexpr size_t maxSource=1024, maxProfile=2048, maxDownload=24576;
struct Profile {
  char local[16]={},host[128]={},secret[45]={},peer[45]={},psk[45]={};
  uint16_t port=0,keep=25,mtu=1280;
};
enum Kind { Invalid, WireGuard, Xray, Other, Web, Multiple };
inline bool number(const char *s,unsigned lo,unsigned hi){
  if(!*s || strlen(s)>5 || strspn(s,"0123456789")!=strlen(s))return false;
  unsigned n=atoi(s);return n>=lo && n<=hi;
}
inline bool hostname(const char *s,size_t n){
  if(!n||n>127||s[0]=='.'||s[n-1]=='.'||s[0]=='-'||s[n-1]=='-')return false;
  for(size_t i=0;i<n;++i){
    char c=s[i];
    if(c=='.' && i && s[i-1]=='.')return false;
    if(!(c>='a'&&c<='z')&&!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&c!='.'&&c!='-')return false;
  }
  return true;
}
inline bool source(const char *url){
  if(strncmp(url,"https://",8) || strlen(url)>maxSource)return false;
  const char* h=url+8;const char *p=strchr(h,'/');
  if(!p || !p[1])return false;
  const char *colon=(const char*)memchr(h,':',p-h);
  if(colon){
    char port[6]={};if(p-colon<2 || p-colon>6)return false;
    memcpy(port,colon+1,p-colon-1);
    if(!number(port,1,65535))return false;
  }
  if(!hostname(h,(colon?colon:p)-h))return false;
  for(;*p;p++)if(*p<33 || *p>126 || *p=='#' || *p=='\\')return false;
  return true;
}
inline bool route(const char* url){
  return !strncmp(url,"https://api.openai.com/",23)||!strncmp(url,"https://auth.openai.com/",24);
}
inline char* trim(char *s){
  s+=strspn(s," \t\r\n");size_t n=strlen(s);
  while(n && strchr(" \t\r\n",s[n-1]))s[--n]=0;
  return s;
}
inline int digit(char c){
  if(c>='A'&&c<='Z')return c-'A';
  if(c>='a'&&c<='z')return c-'a'+26;
  if(c>='0'&&c<='9')return c-'0'+52;
  if(c=='+'||c=='-')return 62;
  if(c=='/'||c=='_')return 63;
  return -1;
}
// Decode plain and URL-safe Base64 without allocating a second subscription.
inline bool decode(char *s){
  char *out=s;uint32_t val=0;int bits=0,pad=0;
  for(char *p=s;*p;p++){
    if(strchr(" \t\r\n",*p))continue;
    if(*p=='='){if(++pad>2)return false;continue;}
    int v=digit(*p);if(v<0||pad)return false;
    val=(val<<6)|v;bits+=6;
    if(bits>=8){
      bits-=8;unsigned char c=val>>bits;
      if(!c)return false;
      *out++=c;
    }
  }
  *out=0;
  return out!=s && bits<6 && (!pad||pad*2==bits) && !(val&((1u<<bits)-1));
}
inline bool key(char *dest,const char *s){
  if(*dest || (strlen(s)!=43 && (strlen(s)!=44||s[43]!='=')))return false;
  const char *alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  bool any=false;
  for(int i=0;i<43;i++){
    int v=digit(s[i]);if(v<0 || (i==42 && v%4))return false;
    dest[i]=alphabet[v];any|=v!=0;
  }
  dest[43]='=';return any;
}
inline bool address(Profile& p,char *s){
  s[strcspn(s,",")]=0;char *slash=strchr(s,'/');
  if(slash){*slash++=0;if(!number(slash,0,32))return false;}
  if(*p.local||strlen(s)>=sizeof(p.local))return false;
  strcpy(p.local,s);
  for(int i=0;i<4;i++){
    char* oct=strsep(&s,".");
    if(!oct||!number(oct,0,255)||(oct[0]=='0'&&oct[1]))return false;
    if(!i && (!atoi(oct)||atoi(oct)==127||atoi(oct)>=224))return false;
  }
  return !s;
}
inline bool endpoint(Profile& p,char *s){
  char *colon=strchr(s,':');
  if(*p.host||!colon||!hostname(s,colon-s)||!number(colon+1,1,65535))return false;
  *colon=0;strcpy(p.host,s);p.port=atoi(colon+1);return true;
}
inline bool unescape(char *s){
  char *out=s;
  while(*s){
    if(*s=='%'){
      if(!s[1]||!s[2])return false;
      char pair[]={s[1],s[2],0};char *end=nullptr;int c=strtol(pair,&end,16);
      if(*end || c<33 || c>126)return false;
      *out++=c;s+=3;
    }else *out++=*s++;
  }
  *out=0;return true;
}
inline bool field(Profile& p,char *name,char *v,int section,bool& full){
  if(section!=2 && !strcasecmp(name,"PrivateKey"))return key(p.secret,v);
  if(section!=2 && !strcasecmp(name,"Address"))return address(p,v);
  if(section!=2 && !strcasecmp(name,"MTU")){
    if(!number(v,576,1420))return false;
    p.mtu=atoi(v);return true;
  }
  if(section!=2 && !strcasecmp(name,"DNS"))return true; // Wi-Fi provides DNS.
  if(section==1)return false;
  if(!strcasecmp(name,"PublicKey"))return key(p.peer,v);
  if(!strcasecmp(name,"PresharedKey"))return key(p.psk,v);
  if(!strcasecmp(name,"Endpoint"))return endpoint(p,v);
  if(!strcasecmp(name,"AllowedIPs")){
    if(full)return false;
    char *q;
    while((q=strsep(&v,",")))if(!strcmp(trim(q),"0.0.0.0/0"))full=true;
    return full;
  }
  if(!strcasecmp(name,"PersistentKeepalive")||!strcasecmp(name,"keepalive")){
    if(!number(v,0,65535))return false;
    p.keep=atoi(v);return true;
  }
  return !section && (!strcasecmp(name,"reserved")&&(!*v||!strcmp(v,"0,0,0")));
}
inline bool parse(char *input,Profile& p){
  bool full=false;int section=0;char *q;
  if(!strncmp(input,"wireguard://",12)||!strncmp(input,"wg://",5)){
    input=strstr(input,"://")+3;
    input[strcspn(input,"#")]=0;
    char* secret=strsep(&input,"@");
    if(!input||!unescape(secret)||!key(p.secret,secret))return false;
    char* host=strsep(&input,"?");
    if(!input||!endpoint(p,host))return false;
    while((q=strsep(&input,"&"))){
      char* name=strsep(&q,"=");
      if(!q||!unescape(q)||!field(p,name,q,0,full))return false;
    }
    full=true; // URI without AllowedIPs implies IPv4 default.
  }else{
    while((q=strsep(&input,"\n"))){
      q[strcspn(q,"#;")]=0;q=trim(q);if(!*q)continue;
      if(!strcasecmp(q,"[Interface]")&&!section){section=1;continue;}
      if(!strcasecmp(q,"[Peer]")&&section==1){section=2;continue;}
      char* name=strsep(&q,"=");
      if(!q||!section||!field(p,trim(name),trim(q),section,full))return false;
    }
  }
  return full&&*p.host&&*p.local&&*p.secret&&*p.peer&&strcmp(p.secret,p.peer);
}
inline Kind select(char *raw,char*& profile){
  profile=nullptr;char *s=trim(raw);
  if(!*s)return Invalid;
  if(*s=='<')return Web;
  if(*s!='['&&*s!='{'&&!strstr(s,"://")&&!strstr(s,"[Interface]")){
    if(!decode(s))return Invalid;
    s=trim(s);
  }
  if(*s=='<')return Web;
  if(strstr(s,"[Interface]")){profile=s;return WireGuard;}
  Kind kind=Invalid;
  if(strstr(s,"vless")||strstr(s,"vmess")||strstr(s,"trojan")||strstr(s,"reality"))kind=Xray;
  else if(strstr(s,"://")||strstr(s,"proxies:")||*s=='{'||*s=='[')kind=Other;
  char *line;
  while((line=strsep(&s,"\n"))){
    line=trim(line);
    if(!strncmp(line,"wireguard://",12)||!strncmp(line,"wg://",5)){
      if(profile)return Multiple;
      profile=line;kind=WireGuard;
    }
  }
  return kind;
}
}
