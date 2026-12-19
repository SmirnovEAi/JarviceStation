#include "ble_frames.h"
#include <cassert>
#include <string>
#include <vector>

int main(){
  direct::Input reader;
  std::vector<std::string> lines;
  auto put=[&](const char* record){lines.emplace_back(record?record:"bad");};
  auto feed=[&](const std::string& s){
    reader.add(reinterpret_cast<const uint8_t*>(s.data()),s.size(),put);
  };
  std::string cmd=u8R"({"op":"run","text":"Джарвис, проверка связи"})";
  for(char c:cmd)feed(std::string(1,c));
  assert(lines.empty());
  feed("\n\n{}\n");
  assert(lines.size()==2 && lines[0]==cmd && lines[1]=="{}");
  assert(reader.used==0 && reader.bytes[0]==0);
  feed(std::string(direct::maxLine,'a')+"\n");
  assert(lines.back().size()==direct::maxLine);
  feed(std::string(direct::maxLine+1,'a')+cmd+"\n");
  assert(lines.back()=="bad");
  feed(std::string("x\0",2)+cmd+"\n");
  assert(lines.back()=="bad");
  feed("discard on disconnect");
  reader.reset();
  feed(cmd+"\n");
  assert(lines.size()==6 && lines.back()==cmd);
  for(auto op:{"run","status","wifi","scan","stop"})assert(direct::allowed(op));
  for(auto op:{"keys","bleStart","node","authStart","events","vpn","inviteAudio","runX",""})
    assert(!direct::allowed(op));
  assert(!direct::allowed(nullptr));
}
