#pragma once
#include <mbedtls/md.h>
#include "alice.h"
using prefs::get;
String recognize() {
  if(!speechAccess::configured())return "";
  if(WiFi.status()!=WL_CONNECTED || time(nullptr)<1700000000)return "";
  // Fixed maximum recording in RAM. No microphone data is written to flash.
  const int capacity=64000;
  std::unique_ptr<int16_t[]> pcm(new(std::nothrow) int16_t[capacity/2]);
  if(!pcm || !audio::start(true))return "";
  int samples=0; int32_t chunk[256];size_t got=0;
  progress("Говорите. Отпустите BOOT для отправки.");
  uint32_t start=millis();
  while(!cancelled && digitalRead(9)==LOW && samples<capacity/2 && millis()-start<4300) {
    if(i2s_read(audio::port,chunk,sizeof(chunk),&got,pdMS_TO_TICKS(80))!=ESP_OK)break;
    for(int i=1;i<int(got/4) && samples<capacity/2;i+=2) {
      int x=(chunk[i]>>15)+(chunk[i-1]>>15);
      pcm[samples++]=int16_t(constrain(x,-32768,32767));
    }
  }
  audio::end();
  if(samples<2000 || cancelled)return "";
  progress("Шлю запись в SpeechKit…");
  Https http;
  if(!speechAccess::recognize(http,(uint8_t*)pcm.get(),samples*2))return "";
  pcm.reset();
  DynamicJsonDocument res(2048);
  if(deserializeJson(res,http))return "";
  return res["result"]|"";
}

bool speak(const String& answer) {
  if(!get("speech").length())return false;
  for(unsigned off=0;off<answer.length() && !cancelled;){
    unsigned end=std::min((unsigned)answer.length(),off+1600u);
    if(end<answer.length()){
      int split=answer.lastIndexOf(' ',end);
      if(split>int(off+700))end=split;
      while(end>off && (uint8_t(answer[end])&0xC0)==0x80)--end;
    }
    if(end<=off)return false;
    String body="format=lpcm&sampleRateHertz=16000&lang=ru-RU&voice=alena&text="+encodeText(answer.substring(off,end));
    Https http;http.noLogging=true;
    if(!http.post("https://tts.api.cloud.yandex.net/speech/v1/tts:synthesize","Api-Key "+get("speech"),body,
       "application/x-www-form-urlencoded") || !audio::speech(http))return false;
    off=end;
  }
  return !cancelled;
}

String assistant(const String& question,bool gpt) {
  String answer;
  if(gpt && alice::selected()){
    lastKind=events::Alice;
    String issue=alice::run(question,answer);
    if(issue.length())return issue;
  }else if(gpt && profile::connected){
    portal::CloudAccess lease;
    String issue=chat::run(question,answer);
    if(issue.length())return issue;
  }else{
    if(gpt)portal::pauseTLS();
    String token=get(gpt?"OPENAI_API_KEY":"ANTHROPIC_API_KEY");
    String model=get(gpt?"OPENAI_MODEL":"ANTHROPIC_MODEL");
    if(!token.length()||!model.length())return "Настройте вход и модель в разделе «Интеграции».";
    DynamicJsonDocument request(5200);
    request["model"]=model;
    if(gpt){
      request["store"]=false;request["input"]=question;request["max_output_tokens"]=650;
    }else{
      request["max_tokens"]=650;
      JsonObject m=request.createNestedArray("messages").createNestedObject();m["role"]="user";m["content"]=question;
    }
    if(request.overflowed())return "Слишком длинный запрос.";
    Https http;
    if(!http.post(gpt?"https://api.openai.com/v1/responses":"https://api.anthropic.com/v1/messages",
       gpt?"Bearer "+token:token,jsonString(request),"application/json",!gpt))return http.error();
    StaticJsonDocument<320> filter;
    if(gpt)filter["output"][0]["content"][0]["text"]=true;
    else filter["content"][0]["text"]=true;
    DynamicJsonDocument reply(8000);
    if(deserializeJson(reply,http,DeserializationOption::Filter(filter)))return "Ошибка чтения ответа модели.";
    if(gpt){
      for(JsonObject part:reply["output"].as<JsonArray>())
        for(JsonObject item:part["content"].as<JsonArray>())answer+=item["text"]|"";
    }else answer=reply["content"][0]["text"]|"";
  }
  if(!answer.length())return "Ответ без текста.";
  if(answer.length()>3500){unsigned cut=3500;while((uint8_t(answer[cut])&0xc0)==0x80)--cut;answer=answer.substring(0,cut)+"…";}
  sent=true;progress(answer);
  if(gpt && !cancelled){
    if(!get("speech").length())answer+="\nДля озвучки сохраните ключ SpeechKit.";
    else if(!speak(answer)){
      answer+="\nОзвучка недоступна. Проверьте ключ SpeechKit, платёжный аккаунт и сеть.";
    }
  }
  return answer;
}

#include "music.h"
#include "integrations.h"

String executeCommand(const String& raw) {
  using namespace commands;
  String input=raw;
  if(raw=="\x02"){
    Https http;
    bool uploaded=speechAccess::recognize(http,nullptr,links::total,links::pull);
    DynamicJsonDocument reply(3100);
    if(uploaded && !deserializeJson(reply,http))input=reply["result"]|"";
    else input="";
    bool wake=!cancelled && commands::hasWake(input.c_str());
    links::finish(wake);
    if(!uploaded){
      if(WiFi.status()!=WL_CONNECTED)return "ESP32 потеряла Wi-Fi. Проверьте сеть в верхней панели.";
      if(http.code==401||http.code==403)return speechAccess::error(http.code);
      if(http.code==429)return "SpeechKit временно ограничил запросы. Повторите позже.";
      return "Не удалось передать речь. Проверьте соединение с микрофоном и доступность SpeechKit.";
    }
    if(!input.length())return "SpeechKit не распознал речь. Проверьте выбранный микрофон.";
    if(!wake)return "Жду обращения Джарвис.";
  }
  if(raw=="\x01"){
    if(!speechAccess::configured())return "Укажите ключ SpeechKit.";
    input=recognize();
    if(!input.length())return "Нет распознанной речи. Проверьте INMP441, время, сеть и SpeechKit.";
    if(!commands::hasWake(input.c_str()))return "Начните с имени Джарвис.";
  }
  auto action=parse(input.c_str());
  lastKind=events::route(action.kind);
  String tail(action.text.c_str());
  if(cancelled)return "Остановлено.";
  switch(action.kind) {
    case Check:sent=true;return "Связь работает. Команду обработала ESP32-C3.";
    case Stop:return "Остановлено.";
    case Test:return audio::tone();
    case Wake:sent=services::wake();return sent?"Пакет Wake-on-LAN отправлен.":"Настройте адрес Wake-on-LAN и Wi-Fi.";
    case Unknown:return "Неизвестная команда.";
    default: break;
  }
  if(WiFi.status()!=WL_CONNECTED)return "Подключите ESP32 к Wi-Fi через сайт.";
  if(time(nullptr)<1700000000)return "Жду синхронизации времени для HTTPS.";
  if(!tail.length() && action.kind!=Next && action.kind!=Home)return "После обращения укажите команду.";
  switch(action.kind){
    case Gpt:case Claude:return assistant(tail,action.kind==Gpt);
    case Music:case Next:return music::play(tail,action.kind==Next);
    default:return integration(action.kind,tail);
  }
}
