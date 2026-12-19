#include <cassert>
#include <string>
#include <iostream>
#include <vector>
#include "vpn_profile.h"
namespace sub=subscription;
using std::string;
sub::Kind check(string input){
  std::vector<char> buffer(input.begin(),input.end());buffer.push_back(0);
  char* item=nullptr;
  auto k=sub::select(buffer.data(),item);
  if(k!=sub::WireGuard)return k;
  sub::Profile p;
  if(!sub::parse(item,p))return sub::Invalid;
  assert(p.port==51820 && string(p.host)=="test.example" && string(p.local)=="10.0.0.2");
  return k;
}
int main(){
  string a=string(42,'B')+"A=",b=string(42,'C')+"A=";
  string line="wireguard://"+a+"@test.example:51820?publickey="+b+"&address=10.0.0.2%2F32";
  string conf="[Interface]\r\nAddress = 10.0.0.2/32\r\nPrivateKey="+a+"\n[Peer]\nEndpoint=test.example:51820\nPublicKey="+b+"\nAllowedIPs=0.0.0.0/0, ::/0\n";
  assert(check(line)==sub::WireGuard);
  string encoded;
  std::getline(std::cin,encoded);
  assert(check(encoded)==sub::WireGuard);
  assert(check("vless://dummy\n"+line+"#node")==sub::WireGuard);
  assert(check(line+"\n"+line)==sub::Multiple);
  assert(check(conf)==sub::WireGuard);
  assert(check(conf+"PresharedKey="+b+"\nPersistentKeepalive=25\n")==sub::WireGuard);
  assert(check(conf+"PostUp=invalid")==sub::Invalid);
  assert(check(conf+"[Peer]\nEndpoint=other.example:51820")==sub::Invalid);
  assert(check(line+"&allowedIPs=10.0.0.0/8")==sub::Invalid);
  assert(check(line+"&reserved=1,2,3")==sub::Invalid);
  assert(check(line+"&publickey=abc")==sub::Invalid);
  assert(check(line+"&mtu=9999")==sub::Invalid);
  assert(check("dmxlc3M6Ly9kdW1teQ==")==sub::Xray);
  assert(check("vless://dummy")==sub::Xray);
  assert(check("trojan://dummy")==sub::Xray);
  assert(check("ss://dummy")==sub::Other);
  assert(check("<html>")==sub::Web);
  assert(check("wg://not-a-profile")==sub::Invalid);
  assert(check("AAAA")==sub::Invalid);
  assert(check("!")==sub::Invalid);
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
