#pragma once
#include <mbedtls/rsa.h>
#include <mbedtls/sha256.h>

namespace identity {
String url64(const uint8_t *bytes,size_t n) {
  String s=prefs::b64(bytes,n);s.replace('+','-');s.replace('/','_');s.replace("=","");return s;
}
String random() {uint8_t b[32];esp_fill_random(b,sizeof(b));return url64(b,sizeof(b));}
bool decode(String input,uint8_t *out,size_t cap,size_t &n) {
  if(!input.length() || input.length()%4==1)return false;
  input.replace('-','+');input.replace('_','/');
  while(input.length()%4)input+='=';
  return !mbedtls_base64_decode(out,cap,&n,(const uint8_t*)input.c_str(),input.length());
}
bool signature(const String& signedPart,const String& sig,const String& kid) {
  String modulus,exponent;
  {
    Https h;if(!h.open("https://auth.openai.com/.well-known/jwks.json"))return false;
    StaticJsonDocument<384> filter;
    for(auto name:{"kty","kid","alg","use","n","e"})filter["keys"][0][name]=true;
    DynamicJsonDocument keys(9000);
    if(deserializeJson(keys,h,DeserializationOption::Filter(filter)))return false;
    for(JsonObject k:keys["keys"].as<JsonArray>()){
      if(k["kid"]!=kid || k["kty"]!="RSA" || (k.containsKey("use")&&k["use"]!="sig") ||
         (k.containsKey("alg")&&k["alg"]!="RS256"))continue;
      if(modulus.length())return false;
      modulus=k["n"]|"";exponent=k["e"]|"";
    }
  }
  uint8_t n[512],e[8],bytes[512],digest[32];size_t nl=0,el=0,sl=0;
  if(!decode(modulus,n,sizeof(n),nl)||nl<256||!decode(exponent,e,sizeof(e),el)||
     !decode(sig,bytes,sizeof(bytes),sl)||sl!=nl ||
     mbedtls_sha256_ret((const uint8_t*)signedPart.c_str(),signedPart.length(),digest,0))return false;
  mbedtls_rsa_context rsa;mbedtls_rsa_init(&rsa,MBEDTLS_RSA_PKCS_V15,0);
  bool valid=!mbedtls_rsa_import_raw(&rsa,n,nl,nullptr,0,nullptr,0,nullptr,0,e,el)
    && !mbedtls_rsa_complete(&rsa) && !mbedtls_rsa_check_pubkey(&rsa) && mbedtls_rsa_get_len(&rsa)==sl
    && !mbedtls_rsa_pkcs1_verify(&rsa,nullptr,nullptr,MBEDTLS_RSA_PUBLIC,MBEDTLS_MD_SHA256,32,digest,bytes);
  mbedtls_rsa_free(&rsa);return valid;
}
bool verify(const String& jwt,const String& client,const String& nonce,const String& prior,String& subject) {
  int a=jwt.indexOf('.'),b=jwt.lastIndexOf('.');
  if(a<1||a>1000||b<=a+1||b>10000||jwt.length()>11000)return false;
  String kid;
  {
    uint8_t header[800];size_t n;
    StaticJsonDocument<512> j;
    if(!decode(jwt.substring(0,a),header,sizeof(header),n)||deserializeJson(j,header,n)||j["alg"]!="RS256")return false;
    kid=j["kid"]|"";if(!kid.length())return false;
  }
  if(!signature(jwt.substring(0,b),jwt.substring(b+1),kid))return false;
  prefs::Ptr data(new(std::nothrow) uint8_t[b-a]);size_t length=0;
  if(!data||!decode(jwt.substring(a+1,b),data.get(),b-a,length))return false;
  StaticJsonDocument<320> wanted;
  for(auto key:{"iss","aud","azp","sub","nonce","exp","iat"})wanted[key]=true;
  DynamicJsonDocument claims(1600);
  if(deserializeJson(claims,data.get(),length,DeserializationOption::Filter(wanted)))return false;
  bool aud=claims["aud"]==client;
  for(auto x:claims["aud"].as<JsonArray>())if(x==client)aud=true;
  if(!aud || ((claims.containsKey("azp")||claims["aud"].size()>1) && claims["azp"]!=client))return false;
  subject=claims["sub"]|"";
  return accounts::identityOK(claims["iss"]|"",subject.c_str(),prior.c_str(),claims["nonce"]|"",nonce.c_str(),
          claims["iat"].as<int64_t>(),claims["exp"].as<int64_t>(),time(nullptr));
}
}
