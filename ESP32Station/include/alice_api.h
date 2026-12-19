#pragma once
#include <cstring>
#include <ArduinoJson.h>

namespace alice {
constexpr char endpoint[]="https://ai.api.cloud.yandex.net/foundationModels/v1/completion";
constexpr char model[]="/aliceai-llm";
inline bool folderOK(const char *s){
  return s && strlen(s)==20 && strspn(s,"abcdefghijklmnopqrstuvwxyz0123456789")==20;
}
// The caller owns the URI and the prompt until serialization has finished.
inline void request(JsonDocument& d,const char *uri,const char *prompt){
  d["modelUri"]=uri;
  auto options=d.createNestedObject("completionOptions");
  options["stream"]=false;
  options["maxTokens"]="650";
  auto messages=d.createNestedArray("messages");
  auto system=messages.createNestedObject();
  system["role"]="system";
  system["text"]="Ответь на вопрос кратко и понятно. Твой ответ прочитают вслух. Пиши без разметки.";
  auto user=messages.createNestedObject();
  user["role"]="user";
  user["text"]=prompt;
}
enum class State { Complete, Truncated, Filtered, Invalid };
template<class Input> State read(Input& input,JsonDocument& doc,const char*& text){
  text=nullptr;
  StaticJsonDocument<512> filter;
  // Native REST may return a result envelope or a direct CompletionResponse.
  for(bool wrapped:{false,true}){
    auto root=wrapped?filter["result"].to<JsonObject>():filter.to<JsonObject>();
    auto item=root.createNestedArray("alternatives").createNestedObject();
    item["status"]=true;
    item["message"]["text"]=true;
  }
  if(filter.overflowed() || deserializeJson(doc,input,DeserializationOption::Filter(filter)))return State::Invalid;
  JsonObjectConst root=doc.as<JsonObjectConst>();
  if(root.containsKey("result"))root=root["result"].as<JsonObjectConst>();
  JsonObjectConst part=root["alternatives"][0].as<JsonObjectConst>();
  const char *status=part["status"]|"";
  if(!strcmp(status,"ALTERNATIVE_STATUS_CONTENT_FILTER"))return State::Filtered;
  bool truncated=!strcmp(status,"ALTERNATIVE_STATUS_TRUNCATED_FINAL");
  if(!truncated && strcmp(status,"ALTERNATIVE_STATUS_FINAL"))return State::Invalid;
  const char *out=part["message"]["text"]|"";
  if(!*out)return State::Invalid;
  text=out;
  return truncated?State::Truncated:State::Complete;
}
}
