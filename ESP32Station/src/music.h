#pragma once
namespace music {
String ids[6],titles[6];
int total=0,next=0;
bool cdn(const String& url){
  if(!url.startsWith("https://"))return false;
  int slash=url.indexOf('/',8); if(slash<9)return false;
  String host=url.substring(8,slash);
  for(char c:host)if(!isalnum(c)&&c!='-'&&c!='.')return false;
  return host.endsWith(".yandex.net")||host.endsWith(".yandex.ru");
}
String tag(const String& xml,const String& name){
  String open="<"+name+">";int start=xml.indexOf(open); if(start<0)return "";
  start+=open.length();int stop=xml.indexOf("</"+name+">",start);
  return stop>start?xml.substring(start,stop):String();
}
// Interoperate with the authorized, non-preview MP3 variant of yandex-music 3.2.3.
String streamUrl(String url,bool direct){
  if(!cdn(url))return "";
  if(direct)return url;
  Https http;
  if(!http.open(url))return "";
  String xml;
  while(xml.length()<4096){int c=http.read();if(c<0)break;xml+=char(c);}
  String host=tag(xml,"host"),path=tag(xml,"path"),ts=tag(xml,"ts"),salt=tag(xml,"s");
  if(!path.startsWith("/") || !ts.length() || !salt.length() || !cdn("https://"+host+"/"))return "";
  String src="XGRlBW9FXlekgbPrRHuSiA"+path.substring(1)+salt;
  uint8_t digest[16];
  if(mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_MD5),(uint8_t*)src.c_str(),src.length(),digest))return "";
  char checksum[33];
  for(int i=0;i<16;i++)snprintf(checksum+i*2,3,"%02x",digest[i]);
  return "https://"+host+"/get-mp3/"+checksum+"/"+ts+path;
}
String play(const String& query,bool more){
  String auth=get("music");
  if(!auth.length())return "Нужна авторизация Яндекс Музыки.";
  auth="OAuth "+auth;
  if(!more){
    total=next=0;
    Https http;
    if(!http.open("https://api.music.yandex.net/search?type=track&page=0&text="+encodeText(query),auth))return http.error();
    StaticJsonDocument<288> filter;
    filter["result"]["tracks"]["results"][0]["id"]=true;
    filter["result"]["tracks"]["results"][0]["title"]=true;
    DynamicJsonDocument found(12500);
    if(deserializeJson(found,http,DeserializationOption::Filter(filter)))return "Не удалось прочитать результаты поиска.";
    for(JsonObject tr:found["result"]["tracks"]["results"].as<JsonArray>()){
      String id=tr["id"].as<String>();
      if(!id.length()||id.length()>19||strspn(id.c_str(),"0123456789")!=id.length())continue;
      ids[total]=id;titles[total]=tr["title"]|"Трек";
      if(++total>=6)break;
    }
  }
  if(next>=total)return "В очереди нет треков.";
  int index=next++;
  String url;bool direct=false;
  {
    Https http;
    if(!http.open("https://api.music.yandex.net/tracks/"+ids[index]+"/download-info",auth))return http.error();
    DynamicJsonDocument info(8192);
    if(deserializeJson(info,http))return "Нет сведений о доступных форматах.";
    for(JsonObject option:info["result"].as<JsonArray>()) {
      if(option["codec"]!="mp3" || !option["preview"].is<bool>() || option["preview"].as<bool>())continue;
      url=option["downloadInfoUrl"]|"";direct=option["direct"]|false;
      if(cdn(url))break;
    }
  }
  if(cancelled)return "Остановлено.";
  url=streamUrl(url,direct);
  if(!cdn(url))return "Нет доступного полного MP3. Проверьте подписку и права.";
  Https stream;
  if(!stream.open(url))return stream.error();
  progress("Играет · "+titles[index]);
  return audio::mp3(stream)?"Трек завершён.":"Не удалось завершить декодирование MP3.";
}
}
