#pragma once
bool secureHost(const String& s){
  if(!s.startsWith("https://")||s.length()<9)return false;
  for(unsigned i=8;i<s.length();i++)if(!isalnum(s[i]) && !strchr(".-:",s[i]))return false;
  return true;
}
String toHex(const uint8_t *src,int n){
  String out;
  for(int i=0;i<n;i++){char pair[3];snprintf(pair,3,"%02x",src[i]);out+=pair;}
  return out;
}
String pcCommand(bool code,const String& text){
  String host=get("PC_URL"),key=get("PC_KEY");
  if(!secureHost(host)||key.length()<32)return "Задайте HTTPS-адрес и ключ агента ПК.";
  DynamicJsonDocument body(4800);
  body["action"]=code?"code":text=="статус пк"?"status":text=="результат кода"?"result":"lock";
  body["prompt"]=code?text:String();
  if(body.overflowed())return "Запрос слишком длинный.";
  String payload=jsonString(body);
  String stamp=String((unsigned long)time(nullptr));
  uint8_t random[16];esp_fill_random(random,16);
  String nonce=toHex(random,16);
  String msg="POST\n/v1/pc\n"+stamp+"\n"+nonce+"\n"+payload;
  uint8_t mac[32];
  if(mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),(const uint8_t*)key.c_str(),key.length(),
    (const uint8_t*)msg.c_str(),msg.length(),mac))return "Не удалось подписать запрос.";
  Https http;
  http.stamp=stamp;http.nonce=nonce;http.signature=toHex(mac,32);
  if(!http.post(host+"/v1/pc","",payload))return http.error();
  DynamicJsonDocument reply(5400);
  if(deserializeJson(reply,http))return "Ошибка ответа агента.";
  return reply["message"]|"ПК не ответил.";
}
String tvAction(String arg) {
  bool ya=arg.startsWith("яндекс тв ");
  String op=arg.substring(ya?strlen("яндекс тв "):strlen("сбер тв "));
  const bool power=op=="включи"||op=="выключи",volume=op=="громче"||op=="тише";
  if(!power && !volume && op!="без звука" && op!="верни звук")return "Проверьте команду ТВ.";
  DynamicJsonDocument data(1100);
  Https http;
  if(ya){
    String id=get("YANDEX_TV_ID"),token=get("SMARTBOARD_YANDEX_HOME_TOKEN");
    if(!id.length()||!token.length())return "Настройте Яндекс ТВ.";
    auto dev=data.createNestedArray("devices").createNestedObject();dev["id"]=id;
    auto act=dev.createNestedArray("actions").createNestedObject();
    act["type"]=String("devices.capabilities.")+(power?"on_off":volume?"range":"toggle");
    auto st=act.createNestedObject("state");st["instance"]=power?"on":volume?"volume":"mute";
    if(volume){st["relative"]=true;st["value"]=op=="громче"?1:-1;}
    else st["value"]=op=="включи"||op=="без звука";
    if(!http.post("https://api.iot.yandex.net/v1.0/devices/actions","Bearer "+token,jsonString(data)))return http.error();
    DynamicJsonDocument reply(2048);
    if(deserializeJson(reply,http)||reply["devices"][0]["capabilities"][0]["state"]["action_result"]["status"]!="DONE")
      return "Яндекс Дом не подтвердил действие.";
  }else{
    String host=get("HA_URL"),entity=get("SBER_TV_ENTITY"),token=get("HA_TOKEN");
    if(!secureHost(host)||!entity.startsWith("media_player.")||!token.length())return "Настройте Home Assistant.";
    data["entity_id"]=entity;
    String service=power?(op=="включи"?"turn_on":"turn_off"):volume?(op=="громче"?"volume_up":"volume_down"):"volume_mute";
    if(!power&&!volume)data["is_volume_muted"]=op=="без звука";
    if(!http.post(host+"/api/services/media_player/"+service,"Bearer "+token,jsonString(data)))return http.error();
  }
  return "Команда ТВ принята.";
}
String integration(commands::Kind kind,const String& text) {
  using namespace commands;
  if(kind==Code||kind==Computer)return pcCommand(kind==Code,text);
  if(kind==TV)return tvAction(text);
  Https http;
  if(kind==Home){
    String token=get("SMARTBOARD_YANDEX_HOME_TOKEN");if(!token.length())return "Настройте Яндекс Дом.";
    if(!http.open("https://api.iot.yandex.net/v1.0/user/info","Bearer "+token))return http.error();
    return "Яндекс Дом доступен.";
  }
  bool spotify=kind==Spotify || kind==SpotifyPlay;
  if(!spotify && kind!=YouTube)return "Неизвестная интеграция.";
  String token;
  if(spotify){String error=services::spotify(token);if(error.length())return error;}
  else token=get("YOUTUBE_API_KEY");
  if(!token.length()){
    if(!spotify)return "https://music.youtube.com/search?q="+encodeText(text);
    return "Укажите токен или параметры PKCE Spotify.";
  }
  String url=spotify?"https://api.spotify.com/v1/search?type=track&limit=1&q="+encodeText(text):
    "https://www.googleapis.com/youtube/v3/search?part=snippet&type=video&videoCategoryId=10&maxResults=1&q="+encodeText(text);
  if(!spotify)http.googleKey=token;
  if(!http.open(url,spotify?"Bearer "+token:String()))return http.error();
  StaticJsonDocument<320> filter;
  if(spotify)filter["tracks"]["items"][0]["id"]=true;
  else filter["items"][0]["id"]["videoId"]=true;
  DynamicJsonDocument res(900);
  if(deserializeJson(res,http,DeserializationOption::Filter(filter)))return "Ошибка ответа музыкального сервиса.";
  http.close();
  if(!spotify){
    String id=res["items"][0]["id"]["videoId"]|"";
    return id.length()==11?"https://music.youtube.com/watch?v="+id:String("Трек не найден.");
  }
  String id=res["tracks"]["items"][0]["id"]|"";
  if(!id.length()||id.length()>64)return "Трек не найден.";
  for(char c:id)if(!isalnum(c))return "Ошибка идентификатора Spotify.";
  if(kind==SpotifyPlay){
    Https player;player.put=true;
    String body="{\"uris\":[\"spotify:track:"+id+"\"]}";
    if(!player.post("https://api.spotify.com/v1/me/player/play","Bearer "+token,body))
      return player.code==403||player.code==404?String("Проверьте Premium, доступ и активное устройство Spotify Connect."):player.error();
  }
  return "https://open.spotify.com/track/"+id;
}
