#pragma once
#include "alice_api.h"
namespace alice {
bool selected(){return prefs::values["GPT_PROVIDER"]=="alice";}
bool configured(){
  return folderOK(prefs::values["ALICE_FOLDER_ID"]|"") && prefs::get("ALICE_API_KEY").length();
}
// Never echo a provider response body or store it in the event journal.
String failure(Https& http){
  if(http.code==401)return "Алиса AI не приняла API-ключ (HTTP 401).";
  if(http.code==402||http.code==403){
    char data[1025];int n=http.take((uint8_t*)data,sizeof(data)-1);
    data[std::max(n,0)]=0;
    if(http.code==402 || strcasestr(data,"billing") || strcasestr(data,"payment"))
      return "Алиса AI · проверьте привязку и статус платёжного аккаунта Яндекс Облака.";
    return "Алиса AI · нет доступа (HTTP 403). Проверьте платёжный аккаунт, ID каталога и роль ai.languageModels.user.";
  }
  if(http.code==429)return "Алиса AI · превышен лимит запросов. Проверьте квоту.";
  return "Алиса AI · "+http.error();
}
String run(const String& prompt,String& answer){
  if(!configured())return "В Интеграциях укажите API-ключ Алисы AI и ID каталога.";
  portal::CloudAccess lease;
  Https http;
  http.noLogging=true;
  {
    const String uri="gpt://"+prefs::get("ALICE_FOLDER_ID")+model;
    if(uri.length()!=26+strlen(model))return "Ошибка подготовки модели Алисы.";
    StaticJsonDocument<640> doc;
    request(doc,uri.c_str(),prompt.c_str());
    String body;
    if(doc.overflowed()||serializeJson(doc,body)!=measureJson(doc))return "Ошибка подготовки вопроса для Алисы.";
    if(!http.post(endpoint,"Api-Key "+prefs::get("ALICE_API_KEY"),body))return failure(http);
  }
  DynamicJsonDocument doc(7600);
  const char* text=nullptr;
  const auto state=read(http,doc,text);
  if(state==State::Filtered)return "Алиса AI не может ответить на этот запрос.";
  if(state==State::Invalid)return "Алиса AI не вернула завершённый текстовый ответ.";
  answer=text;
  if(state==State::Truncated)answer+="…";
  return "";
}
}
