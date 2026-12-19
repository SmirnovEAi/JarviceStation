#include <cassert>
#include <string>
#include <iostream>
#include <vector>
#include "vpn_nodes.h"
namespace sub=subscription;
using std::string;
string codes;
sub::ReadResult check(string input){
  std::vector<char> buffer(input.begin(),input.end());buffer.push_back(0);
  codes.clear();
  return sub::catalog(buffer.data(),[](unsigned i,const sub::Profile& p,const char* cc){
    assert(i==codes.size()/2 && sub::code(cc));
    codes+=cc;
    assert(p.port==51820 && string(p.host)=="test.example" && string(p.local)=="10.0.0.2");
    return true;
  });
}
void ranking(){
  sub::Sample all[32];
  all[0].ip=1;
  all[1].ip=2;all[1].ms[0]=90;all[1].received=1;
  all[2].ip=3;all[2].ms[0]=7;all[2].ms[1]=200;all[2].ms[2]=11;all[2].received=3;
  all[31].ip=4;all[31].ms[0]=10;all[31].ms[1]=11;all[31].received=2;
  assert(all[0].score()==sub::noPing && all[2].score()==11 && all[31].score()==11);
  uint32_t tried=0;
  for(int expected:{2,31,1,0,-1}){
    assert(sub::nextBest(all,32,tried)==expected);
    if(expected>=0)tried|=1u<<expected;
  }
  assert(sub::includes("NLDEDEXX","") && sub::includes("NLDEDEXX","DE"));
  assert(!sub::includes("NLDEDEXX","LD") && !sub::includes("NLDEDEXX","D"));
  assert(!sub::accepts("NLDEDEXX","DE",0) && sub::accepts("NLDEDEXX","DE",1));
  assert(sub::accepts("NLDEDEXX","",3) && !sub::accepts("NLDEDEXX","",4));
}
int main(){
  string a=string(42,'B')+"A=",b=string(42,'C')+"A=";
  string line="wireguard://"+a+"@test.example:51820?publickey="+b+"&address=10.0.0.2%2F32";
  string conf="[Interface]\r\nAddress = 10.0.0.2/32\r\nPrivateKey="+a+"\n[Peer]\nEndpoint=test.example:51820\nPublicKey="+b+"\nAllowedIPs=0.0.0.0/0, ::/0\n";
  assert(check(line)==sub::Parsed);
  string encoded;
  std::getline(std::cin,encoded);
  assert(check(encoded)==sub::Parsed && codes=="DEFR");
  assert(check("vless://dummy\n"+line+"#node")==sub::Parsed);
  assert(check(line+"\n"+line)==sub::Parsed);
  assert(codes=="XXXX");
  assert(check(line+"#%F0%9F%87%B3%F0%9F%87%B1%20Amsterdam\n"+line+"#DE-1\n"+line+"#Финляндия")==sub::Parsed && codes=="NLDEFI");
  assert(check(line+"#%D0%A1%D0%A8%D0%90\n"+line+"#UK\n"+line+"#🇩")==sub::Parsed && codes=="USGBXX");
  assert(check("wg://bogus\n"+line+"#🇫🇷\nvless://dummy")==sub::Parsed && codes=="FR");
  assert(check("# Name = DE-1\n"+conf+"# Name = NL-1\n"+conf)==sub::Parsed && codes=="DENL");
  string list;
  for(unsigned i=0;i<32;++i)list+=line+"\n";
  assert(check(list)==sub::Parsed && codes.size()==64);
  assert(check(list+line)==sub::TooMany);
  assert(check(conf)==sub::Parsed && codes=="XX");
  ranking();
  assert(check(conf+"PresharedKey="+b+"\nPersistentKeepalive=25\n")==sub::Parsed);
  assert(check(conf+"PostUp=invalid")==sub::BadProfile);
  assert(check(conf+"[Peer]\nEndpoint=other.example:51820")==sub::BadProfile);
  assert(check(line+"&allowedIPs=10.0.0.0/8")==sub::BadProfile);
  assert(check(line+"&reserved=1,2,3")==sub::BadProfile);
  assert(check(line+"&publickey=abc")==sub::BadProfile);
  assert(check(line+"&mtu=9999")==sub::BadProfile);
  assert(check("dmxlc3M6Ly9kdW1teQ==")==sub::Unsupported);
  assert(check("vless://dummy")==sub::Unsupported);
  assert(check("trojan://dummy")==sub::Unsupported);
  assert(check("ss://dummy")==sub::Empty);
  assert(check("<html>")==sub::WebPage);
  assert(check("wg://not-a-profile")==sub::BadProfile);
  assert(check("AAAA")==sub::BadProfile);
  assert(check("!")==sub::BadProfile);
  assert(sub::source("https://host.example:443/sub/test?client=1"));
  assert(!sub::source("https://user@host.example/key"));
  assert(!sub::source("https://host.example/a#b"));
  assert(!sub::source("https://host.example/a\nx"));
  assert(!sub::source("http://host.example/sub/test"));
  assert(sub::route("https://api.openai.com/v1/responses"));
  assert(sub::route("https://auth.openai.com/auth"));
  assert(!sub::route("https://api.openai.com.other.test/v1"));
  assert(!sub::route("https://ai.api.cloud.yandex.net/"));
}
