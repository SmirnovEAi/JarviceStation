#pragma once
#include <string>
#include <algorithm>
#include <cstring>
namespace commands {
using std::string;
enum Kind { Unknown, Check, Stop, Test, Gpt, Music, Next, Wake, Code, Computer, Home, TV, Spotify, SpotifyPlay, YouTube, Claude };
struct Intent { Kind kind; string text; };
inline string lower(string s) {
  for (size_t i=0; i<s.size(); i++) {
    unsigned char a=s[i];
    if(a>='A' && a<='Z') s[i]+=32;
    if(a==0xd0 && i+1<s.size()) {
      unsigned char b=s[i+1];
      if (b==0x81) s[i+1]=char(0xb5);
      if (b>=0x90 && b<=0x9f) s[i+1]=char(b+32);
      if (b>=0xa0 && b<=0xaf) { s[i]=char(0xd1); s[i+1]=char(b-32); }
      ++i;
    }
  }
  return s;
}
inline bool starts(const string& s,const string& prefix) {
  return s.compare(0,prefix.size(),prefix)==0 &&
         (s.size()==prefix.size() || strchr(" ,:;.!?-\t\n\r",s[prefix.size()]));
}
inline string rest(const string& s,size_t n) {
  auto p=s.find_first_not_of(" ,:\n\t\r",n);
  return p==string::npos?"":s.substr(p);
}
inline Intent parse(string raw) {
  raw=rest(raw,0);
  string text=lower(raw);
  for (auto wake: {"джарвис","jarvis"}) {
    if (text.compare(0,strlen(wake),wake)!=0) continue;
    auto tail=rest(raw,strlen(wake)), l=lower(tail);
    for (auto name: {"gpt","гпт","джи пи ти","джипити","джи пи ти."})
      if (starts(l,name)) return {Gpt,rest(tail,strlen(name))};
    for (auto name: {"code","код","коуд"})
      if (starts(l,name)) return {Code,rest(tail,strlen(name))};
    if(!starts(text,wake)) return {Unknown,""};
    raw=tail; text=l; break;
  }
  text.erase(text.find_last_not_of(" .?!\n\r\t")+1);
  if (text=="проверка связи" || text=="проверь связь") return {Check,""};
  if (text=="стоп" || text=="стоп музыка" || text=="останови музыку") return {Stop,""};
  if (text=="проверка звука" || text=="включи демо") return {Test,""};
  if (text=="следующий трек" || text=="дальше") return {Next,""};
  if (text=="включи пк") return {Wake,""};
  if (text=="статус пк" || text=="результат кода" || text=="заблокируй пк") return {Computer,text};
  if (text=="проверь умный дом") return {Home,""};
  for(auto vendor: {"яндекс тв","сбер тв"}) {
    if(starts(text,vendor)) return {TV,text};
    for(auto op: {"включи","выключи","громче","тише"})
      if (text==string(op)+" "+vendor) return {TV,string(vendor)+" "+op};
  }
  if(starts(text,"спроси claude")) return {Claude,rest(raw,strlen("спроси claude"))};
  if(starts(text,"спроси клода")) return {Claude,rest(raw,strlen("спроси клода"))};
  for(auto prefix: {"включи ","найди ",""}) {
    for(auto name: {"spotify","спотифай","youtube music","ютуб музыка","ютуб мьюзик"}) {
      string service=string(prefix)+name;
      if(starts(text,service)) return {name[0]=='s'||string(name)=="спотифай"?(string(prefix)=="включи "?SpotifyPlay:Spotify):YouTube,rest(raw,service.size())};
    }
  }
  for(auto p: {"найди песню","включи песню","включи музыку","поставь","включи"})
    if (starts(text,p)) return {Music,rest(raw,strlen(p))};
  return {Unknown,text};
}
inline bool hasWake(const string& raw) {
  string s=lower(rest(raw,0));
  for(auto wake: {"джарвис","jarvis"}) {
    if(starts(s,wake))return true;
    if(s.compare(0,strlen(wake),wake)==0) {
      auto kind=parse(raw).kind;
      return kind==Gpt || kind==Code;
    }
  }
  return false;
}
}
