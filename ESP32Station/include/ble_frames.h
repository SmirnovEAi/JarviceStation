#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace direct {
constexpr size_t maxLine=1024;
struct Input {
  char bytes[maxLine+1]={};
  size_t used=0;
  bool discard=false;
  void reset(){
    volatile char *p=bytes;
    for(size_t i=0;i<used;i++)p[i]=0;
    used=0;discard=false;
  }
  // One UTF-8 JSON object per line, possibly split inside a multibyte character.
  template<class Put> void add(const uint8_t *data,size_t n,Put put){
    for(size_t i=0;i<n;i++){
      uint8_t c=data[i];
      if(c=='\n'){
        if(used || discard)put(discard?nullptr:bytes);
        reset();
      }else if(!c||used==maxLine)discard=true;
      else if(!discard){bytes[used++]=char(c);bytes[used]=0;}
    }
  }
};
inline bool allowed(const char *op){
  return op && (!strcmp(op,"status")||!strcmp(op,"scan")||!strcmp(op,"wifi")||
                !strcmp(op,"run")||!strcmp(op,"stop"));
}
}
