#pragma once
#include "identity.h"
namespace chat {
const char tokenURL[]="https://auth.openai.com/api/accounts/oauth/token";
const char resource[]="https://api.openai.com/v1";
const char callback[]="http://127.0.0.1:1455/auth/callback";
const char form[]="application/x-www-form-urlencoded";
struct Attempt {String state,nonce,verifier,client,subject;uint32_t started=0;} pending;
String modelCache;
String start(){
  profile::Record r;
  if(profile::damaged || !profile::host.length() || !r.load())return "";
  Attempt p;
  p.client=r.get("client_id");p.subject=r.get("subject");
  p.state=identity::random();p.nonce=identity::random();p.verifier=identity::random();p.started=millis();
  uint8_t digest[32];
  if(p.state.length()!=43||p.nonce.length()!=43||p.verifier.length()!=43||
     mbedtls_sha256_ret((const uint8_t*)p.verifier.c_str(),p.verifier.length(),digest,0))return "";
  String link="https://auth.openai.com/api/accounts/authorize?response_type=code&client_id=";
  link+=p.client.length()?encodeText(p.client):String("dynamic_agent_client&agent_name_hint=JarviceStation");
  link+="&ext_agent_host_id="+encodeText(profile::host)+"&redirect_uri="+encodeText(callback)
       +"&resource="+encodeText(resource)+"&state="+p.state+"&nonce="+p.nonce+
       "&scope=openid%20profile%20email%20offline_access%20resource.invoke%20chatgpt.tokens.use.direct&code_challenge_method=S256&code_challenge="+identity::url64(digest,32);
  pending=std::move(p);return link;
}
bool accept(JsonDocument& d,String& code){
  String state=d["state"]|"";
  if(!accounts::callbackOK(millis(),pending.started,state.c_str(),pending.state.c_str()))return false;
  pending.state="";
  String client=d["client"]|"";if(!client.length())client=pending.client;
  code=d["code"]|"";
  if(d["error"]==true || !accounts::belongs(pending.client.c_str(),client.c_str()) ||
     code.length()>2400 || !accounts::safeToken(code.c_str())){pending=Attempt();return false;}
  pending.client=client;return true;
}
String exchange(const String& code) {
  bool refresh=!code.length();
  Attempt p;
  String body;
  if(refresh){
    profile::Record old;
    if(!old.load() || !old.allowed() || !old.get("refresh_token").length())return "Повторите вход в ChatGPT.";
    p.client=old.get("client_id");p.subject=old.get("subject");
    body="grant_type=refresh_token&refresh_token="+encodeText(old.get("refresh_token"));
  }else{
    p=std::move(pending);pending=Attempt();
    body="grant_type=authorization_code&code="+encodeText(code)+"&code_verifier="+p.verifier+
      "&redirect_uri="+encodeText(callback);
  }
  body+="&resource="+encodeText(resource)+"&client_id="+encodeText(p.client);
  String access,renew,id,scope;
  int lifetime=0;
  {
    Https http;
    if(!http.post(tokenURL,"",body,form))return http.loginError();
    body=String();
    StaticJsonDocument<256> filter;
    for(auto k:{"access_token","refresh_token","id_token","token_type","scope","expires_in"})filter[k]=true;
    DynamicJsonDocument data(17600);
    if(deserializeJson(data,http,DeserializationOption::Filter(filter)))return "Ошибка ответа сервера входа.";
    http.close();
    String scheme=data["token_type"]|"Bearer";
    if(!scheme.equalsIgnoreCase("Bearer"))return "Неподдерживаемый тип токена.";
    access=data["access_token"]|"";renew=data["refresh_token"]|"";id=data["id_token"]|"";
    scope=data["scope"]|"";lifetime=data["expires_in"]|0;
    if((!refresh || data.containsKey("scope")) && !accounts::direct(scope.c_str()))return "Нет разрешения на использование плана ChatGPT.";
  }
  if(!accounts::safeToken(access.c_str()) || lifetime<=0 || lifetime>31536000)return "ChatGPT не подтвердил доступ.";
  String subject=p.subject;
  if(!refresh && !identity::verify(id,p.client,p.nonce,p.subject,subject))return "Не удалось подтвердить аккаунт OpenAI.";
  profile::Record saved;
  if(!saved.load())return "Не удалось прочитать профиль.";
  auto &d=saved.doc;
  if(!refresh)d.clear();
  d["client_id"]=p.client.c_str();d["subject"]=subject.c_str();d["host"]=profile::host.c_str();
  d["access_token"]=access.c_str();d["expires"]=uint32_t(time(nullptr))+lifetime;
  if(renew.length())d["refresh_token"]=renew.c_str();
  if(!refresh)d["id_token"]=id.c_str();
  if(scope.length()){
    auto scopes=d.createNestedArray("scopes");int start=0;
    while(start<int(scope.length())){
      int end=scope.indexOf(' ',start);if(end<0)end=scope.length();
      if(end>start)scopes.add(scope.substring(start,end));
      start=end+1;
    }
  }
  if(!saved.allowed() || !profile::put(d))return "Не удалось записать профиль ChatGPT.";
  return "";
}
String token(String& bearer) {
  {
    profile::Record current;
    if(!current.load()||!current.allowed())return "Войдите в ChatGPT.";
    if(current.doc["expires"].as<double>()>time(nullptr)+90){bearer=current.get("access_token");return "";}
  }
  String err=exchange("");
  xSemaphoreTake(guard,portMAX_DELAY);
  events::add(events::ChatRefresh,err.length()?events::Failed:events::Done);
  xSemaphoreGive(guard);
  if(err.length())return err;
  profile::Record current;
  if(!current.load()||!current.allowed())return "Проверьте вход ChatGPT.";
  bearer=current.get("access_token");return "";
}
String disconnect(bool& ok) {
  pending=Attempt();String renew,client,subject;
  {
    profile::Record old;if(!old.load())return "Не удалось прочитать аккаунт.";
    renew=old.get("refresh_token");client=old.get("client_id");subject=old.get("subject");
  }
  bool revoked=false;
  if(renew.length()){
    String endpoint;
    {
      Https http;
      if(http.open("https://auth.openai.com/.well-known/openid-configuration")){
        StaticJsonDocument<96> f;f["revocation_endpoint"]=true;DynamicJsonDocument d(768);
        if(!deserializeJson(d,http,DeserializationOption::Filter(f)))endpoint=d["revocation_endpoint"]|"";
      }
    }
    if(endpoint.startsWith("https://auth.openai.com/")){
      Https http;
      revoked=http.post(endpoint,"","token="+encodeText(renew)+"&token_type_hint=refresh_token&client_id="+encodeText(client),form)&&http.code==200;
    }
  }
  DynamicJsonDocument keep(1024);
  keep["host"]=profile::host;keep["client_id"]=client;keep["subject"]=subject;keep["loggedOut"]=true;
  if(!profile::put(keep))return "Ошибка удаления профиля. Проверьте память.";
  modelCache="";ok=true;
  return revoked?"Выход выполнен.":"Выход выполнен локально. Проверьте отзыв доступа в ChatGPT.";
}
String model(const String& bearer,String& slug){
  Https http;
  if(!http.open("https://api.openai.com/v1/models","Bearer "+bearer))return http.error();
  StaticJsonDocument<196> f;f["models"][0]["slug"]=true;f["models"][0]["visibility"]=true;
  DynamicJsonDocument data(7500);
  if(deserializeJson(data,http,DeserializationOption::Filter(f)))return "Ошибка чтения моделей ChatGPT.";
  for(JsonObject m:data["models"].as<JsonArray>())if(m["visibility"]=="list" && m["slug"].is<const char*>()){
    slug=m["slug"].as<String>();modelCache=slug;return "";
  }
  return "Нет доступных моделей ChatGPT.";
}
String run(const String& prompt,String& answer) {
  String bearer,slug=prefs::get("OPENAI_MODEL");String err=token(bearer);
  if(err.length())return err;
  if(!slug.length())slug=modelCache;
  if(!slug.length()){err=model(bearer,slug);if(err.length())return err;}
  String body;
  {
    StaticJsonDocument<512> req;req["model"]=slug.c_str();req["store"]=false;req["stream"]=true;
    auto msg=req.createNestedArray("input").createNestedObject();msg["role"]="user";msg["content"]=prompt.c_str();
    if(req.overflowed() || serializeJson(req,body)!=measureJson(req))return "Ошибка подготовки запроса.";
  }
  Https http;
  if(!http.post("https://api.openai.com/v1/responses","Bearer "+bearer,body))return http.error();
  bearer=String();body=String();
  StaticJsonDocument<128> filter;filter["type"]=true;filter["delta"]=true;
  DynamicJsonDocument event(4800);
  while(!cancelled && http.peek()>=0){
    String prefix;
    while(http.peek()>=0 && http.peek()!='\n' && prefix.length()<5)prefix+=char(http.read());
    if(prefix=="data:"){
      while(http.peek()==' ')http.read();
      if(http.peek()=='[')break;
      if(deserializeJson(event,http,DeserializationOption::Filter(filter),DeserializationOption::NestingLimit(24)))break;
      if(event["type"]=="response.output_text.delta"){
        const char* piece=event["delta"]|"";
        if(answer.length()<3500)answer+=piece;
      }
      if(event["type"]=="response.completed" && answer.length())return "";
      if(event["type"]=="response.failed"||event["type"]=="response.incomplete"||event["type"]=="error")break;
    }
    int c;do{c=http.read();}while(c!=-1 && c!='\n');
  }
  return "ChatGPT не подтвердил завершение ответа.";
}
}
