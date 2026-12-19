#pragma once
// The audio peripheral never sees these credentials.
namespace services {
String spotifyAccess;
uint32_t spotifyExpiry=0;
bool save(const char* key,const String& value){
  xSemaphoreTake(guard,portMAX_DELAY);
  DynamicJsonDocument updated(8500);
  bool ok=updated.set(prefs::values);
  if(ok){updated[key]=value;ok=prefs::save(updated);}
  xSemaphoreGive(guard);
  return ok;
}
String yandex(const String& code,bool& ok){
  String id=prefs::get("YANDEX_CLIENT_ID"),secret=prefs::get("YANDEX_CLIENT_SECRET");
  if(!id.length() || !secret.length())return "Сохраните Client ID и секрет приложения Яндекса.";
  String token;
  {
    Https h;
    String data="grant_type=authorization_code&code="+encodeText(code)+"&client_id="+encodeText(id)+"&client_secret="+encodeText(secret);
    if(!h.post("https://oauth.yandex.ru/token","",data,chat::form))return h.error();
    StaticJsonDocument<96> filter;filter["access_token"]=true;
    DynamicJsonDocument res(2500);
    if(deserializeJson(res,h,DeserializationOption::Filter(filter)))return "Некорректный ответ Яндекса.";
    token=res["access_token"]|"";
  }
  if(!accounts::safeToken(token.c_str()))return "Яндекс не выдал токен.";
  ok=save("music",token);
  return ok?"Авторизация Яндекса сохранена на ESP32.":"Не удалось сохранить авторизацию.";
}
String spotify(String& access){
  String refresh=prefs::get("SPOTIFY_REFRESH_TOKEN");
  if(!refresh.length()){access=prefs::get("SPOTIFY_ACCESS_TOKEN");return "";}
  String client=prefs::get("SPOTIFY_CLIENT_ID");
  if(!client.length())return "Укажите Client ID Spotify.";
  if(spotifyAccess.length() && time(nullptr)+60<spotifyExpiry){access=spotifyAccess;return "";}
  String rotated;
  uint32_t lifetime=0;
  {
    Https h;
    String body="grant_type=refresh_token&refresh_token="+encodeText(refresh)+"&client_id="+encodeText(client);
    if(!h.post("https://accounts.spotify.com/api/token","",body,chat::form))return h.error();
    DynamicJsonDocument reply(6000);
    if(deserializeJson(reply,h))return "Ошибка обновления Spotify.";
    access=reply["access_token"]|"";lifetime=reply["expires_in"]|0u;rotated=reply["refresh_token"]|"";
  }
  if(!accounts::safeToken(access.c_str())||!lifetime||lifetime>86400)return "Spotify не подтвердил обновление.";
  if(rotated.length() && rotated!=refresh && (!accounts::safeToken(rotated.c_str()) || !save("SPOTIFY_REFRESH_TOKEN",rotated)))
    return "Не удалось сохранить новый токен Spotify.";
  spotifyAccess=access;spotifyExpiry=time(nullptr)+lifetime;return "";
}
String checkMusic(bool& ok){
  String token=prefs::get("music");
  if(!token.length())return "Сначала подключите Яндекс Музыку.";
  Https h;
  if(!h.open("https://api.music.yandex.net/account/status","OAuth "+token))return h.error();
  StaticJsonDocument<192> f;f["result"]["account"]["uid"]=true;
  DynamicJsonDocument reply(768);
  ok=!deserializeJson(reply,h,DeserializationOption::Filter(f)) && !reply["result"]["account"]["uid"].isNull();
  return ok?"Вход в Яндекс Музыку подтверждён.":"Яндекс Музыка не подтвердила вход.";
}
bool macAddress(const String &s,uint8_t *value){
  if(s.length()!=17)return false;
  for(int i=0;i<6;i++){
    if((i && s[i*3-1]!=':') || !isxdigit(s[i*3]) || !isxdigit(s[i*3+1]))return false;
    value[i]=uint8_t(strtol(s.substring(i*3,i*3+2).c_str(),nullptr,16));
  }
  return !(value[0]&1);
}
bool wake(){
  String target=prefs::get("PC_WOL_MAC_ADDR");
  if(!target.length())return wakePc();
  uint8_t mac[6],frame[102];
  if(!macAddress(target,mac)||WiFi.status()!=WL_CONNECTED)return false;
  memset(frame,255,6);
  for(int i=0;i<16;i++)memcpy(frame+6+6*i,mac,6);
  WiFiUDP u;
  return u.beginPacket(WiFi.broadcastIP(),9) && u.write(frame,sizeof(frame))==sizeof(frame) && u.endPacket();
}
}
