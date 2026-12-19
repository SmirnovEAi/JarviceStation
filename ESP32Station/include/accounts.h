#pragma once
#include <string>
#include <cstdint>
namespace accounts {
using std::string;
inline bool containsScope(const string &s,const string &need){
  return (" "+s+" ").find(" "+need+" ")!=string::npos;
}
inline bool direct(const string &scope){
  return containsScope(scope,"chatgpt.tokens.use.direct") && containsScope(scope,"resource.invoke");
}
inline bool clientOK(const string& id){
  return !id.empty() && id.size()<=180 && id!="dynamic_agent_client" &&
    id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-")==string::npos;
}
inline bool belongs(const string& selected,const string& candidate) {
  return clientOK(candidate) && (selected.empty() || selected==candidate);
}
inline bool identityOK(const string &issuer,const string &sub,const string &previous,const string &nonce,
                       const string &expected,int64_t issued,int64_t expires,int64_t now){
  return issuer=="https://auth.openai.com" && !sub.empty() && (previous.empty() || sub==previous)
    && nonce==expected && !expected.empty() && issued>0 && issued<=now+60 && expires>now && expires>issued;
}
inline bool callbackOK(uint32_t now,uint32_t start,const string &state,const string &expected){
  return uint32_t(now-start)<300000 && !expected.empty() && state==expected;
}
inline bool safeToken(const string& value){
  return !value.empty() && value.size()<=6144 && value.find_first_of("\r\n ")==string::npos;
}
}
