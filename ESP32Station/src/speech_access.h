#pragma once
// Only the board reads the selected key. Recognition and synthesis are separate.
namespace speechAccess {
constexpr char checkOp=14;
const char endpoint[]="https://stt.api.cloud.yandex.net/speech/v1/stt:recognize?lang=ru-RU&format=lpcm&sampleRateHertz=8000";
std::atomic<int> status(0);
bool aliceKey(){return prefs::values["STT_USE_ALICE"]==true;}
const char *field(bool alice){return alice?"ALICE_API_KEY":"speech";}
String authorization(bool alice){
  String key=prefs::get(field(alice));key.trim();
  if(key.substring(0,8).equalsIgnoreCase("Api-Key "))key.remove(0,8);
  key.trim();
  return "Api-Key "+key;
}
bool configured(){
  const char* key=prefs::values[field(aliceKey())]|"";
  return *key!=0;
}
bool available(){
  int code=status;
  return configured() && code!=401 && code!=403 && WiFi.status()==WL_CONNECTED && time(nullptr)>1700000000;
}
String error(int code){
  if(code==401)return "SpeechKit не принял API-ключ (401). Проверьте ключ в «Интеграциях».";
  if(code==403)return "SpeechKit отказал в доступе (403). Проверьте роль ai.speechkit-stt.user и доступ к API.";
  if(code==429)return "Достигнут лимит запросов SpeechKit. Повторите позже.";
  if(code>0)return String("Ошибка SpeechKit (HTTP ")+code+").";
  return "Нет ответа SpeechKit. Проверьте сеть и время платы.";
}
bool recognize(Https& http,const uint8_t *data,size_t bytes,int (*pull)(uint8_t*)=nullptr){
  bool ok=http.open(endpoint,authorization(aliceKey()),data,bytes,"application/octet-stream",nullptr,false,pull);
  status=http.code?http.code:-1;
  return ok;
}
// Map provider diagnostics to a fixed message. Never forward the raw body.
String rejection(Https& http){
  if(http.code!=401 && http.code!=403)return error(http.code);
  String detail;
  while(detail.length()<1250){
    int c=http.read();
    if(c<0)break;
    detail+=char(c);
  }
  detail.toLowerCase();
  if(detail.indexOf("scope")>=0)return "Ключу не хватает области yc.ai.speechkitStt.execute.";
  if(detail.indexOf("expired")>=0)return "Срок действия ключа SpeechKit истёк.";
  if(detail.indexOf("disabled")>=0 || detail.indexOf("inactive")>=0)return "Учётные данные SpeechKit отключены.";
  if(detail.indexOf("billing")>=0)return "SpeechKit отклонил запрос из-за состояния платёжного аккаунта.";
  if(detail.indexOf("api key not found")>=0 || detail.indexOf("invalid api key")>=0)return "Яндекс не распознал API-ключ SpeechKit.";
  return error(http.code);
}
// Send only half a second of silence, never microphone audio, to check a key.
// Switching is explicit and persisted only when STT accepts the candidate.
String verify(bool candidate,bool &ok){
  Https http;
  prefs::Ptr silence(new(std::nothrow) uint8_t[8000]());
  if(!silence)return "Недостаточно памяти для проверки SpeechKit.";
  bool accepted=http.open(endpoint,authorization(candidate),silence.get(),8000,"application/octet-stream");
  silence.reset();
  if(!accepted){
    if(candidate==aliceKey())status=http.code?http.code:-1;
    return rejection(http)+(candidate==aliceKey()?"":" Прежний ключ оставлен.");
  }
  DynamicJsonDocument doc(512);
  if(deserializeJson(doc,http) || !doc["result"].is<const char*>())return "Не удалось проверить ответ SpeechKit.";
  http.close();
  if(cancelled)return "Проверка остановлена.";
  if(candidate!=aliceKey()){
    xSemaphoreTake(guard,portMAX_DELAY);
    DynamicJsonDocument next(8500);
    bool saved=next.set(prefs::values);
    if(saved){
      next["STT_USE_ALICE"]=candidate;
      saved=prefs::save(next);
    }
    xSemaphoreGive(guard);
    if(!saved)return "Доступ есть, но выбор ключа не сохранён.";
  }
  status=200;ok=true;
  return candidate?"Распознавание SpeechKit работает с ключом Алисы.":"Доступ к распознаванию SpeechKit подтверждён.";
}
}
