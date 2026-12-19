#pragma once
namespace tunnel {
String note;
constexpr char importOp=8,connectOp=9,offOp=10,forgetOp=11,bootOp=12;
bool commit(const char *url,const char *profile,bool on){
  xSemaphoreTake(guard,portMAX_DELAY);
  DynamicJsonDocument next(8500);
  bool ok=next.set(prefs::values);
  if(ok){
    if(url)next["vpnURL"]=String(url);
    if(profile)next["vpnProfile"]=String(profile);
    next["vpnOn"]=on;
    ok=prefs::save(next);
  }
  xSemaphoreGive(guard);
  return ok;
}
const char saveError[]="Не удалось сохранить VPN на ESP32.";
String fetch(const String& url,prefs::Ptr& buffer){
  Https http;
  if(!http.open(url)){
    if(http.code==502)return "Сервер подписки недоступен (HTTP 502). Повторите позже.";
    if(http.code>=300&&http.code<400)return "Нужна прямая ссылка без переадресации.";
    return http.error();
  }
  if(!esp_http_client_is_chunked_response(http.client) &&
      esp_http_client_get_content_length(http.client)>int(subscription::maxDownload))return "Подписка больше 24 КБ.";
  buffer.reset(new(std::nothrow) uint8_t[subscription::maxDownload+1]);
  if(!buffer)return "Мало памяти для подписки.";
  size_t n=0;
  while(n<=subscription::maxDownload){
    int k=http.take(buffer.get()+n,std::min(size_t(1024),subscription::maxDownload+1-n));
    if(k<0 || cancelled)return "Загрузка прервана.";
    if(!k)break;
    if(memchr(buffer.get()+n,0,k))return "Нужен текстовый профиль без сжатия.";
    n+=k;
  }
  if(n>subscription::maxDownload)return "Подписка больше 24 КБ.";
  if(!n || !esp_http_client_is_complete_data_received(http.client))return "Подписка пуста или загружена не полностью.";
  buffer[n]=0;return "";
}
String load(String& value,bool& ok){
  using namespace subscription;
  if(enabled())return "Сначала отключите VPN.";
  if(!value.length())value=prefs::get("vpnURL");
  if(!value.length())return "Введите ссылку подписки.";
  bool link=source(value.c_str());
  if(!link && (value.startsWith("http")||value.length()>maxProfile))return "Проверьте ссылку HTTPS.";
  prefs::Ptr buffer;
  if(link){
    String err=fetch(value,buffer);
    if(err.length()){
      if(!cancelled && !has("vpnProfile") && !has("vpnURL") && !commit(value.c_str(),nullptr,false))return saveError;
      return "VPN · "+err;
    }
  }
  char *item=nullptr;
  Kind type=subscription::select(link?(char*)buffer.get():value.begin(),item);
  if(type==Xray)return "Подписка Xray (VLESS, VMess или Trojan). Для C3 нужен профиль WireGuard.";
  if(type==Web)return "Сервер вернул страницу. Нужна прямая ссылка на профиль.";
  if(type==Multiple)return "Несколько узлов. Вставьте одну ссылку WireGuard.";
  if(type!=subscription::WireGuard || !item || strlen(item)>maxProfile)return "Не найден профиль WireGuard для ESP32.";
  String profile=item;
  Profile parsed;
  bool valid=parse(item,parsed);
  mbedtls_platform_zeroize(&parsed,sizeof(parsed));
  if(!valid || !profile.length())return "Нужен WireGuard IPv4 с одним узлом и AllowedIPs 0.0.0.0/0.";
  if(cancelled)return "Остановлено.";
  ok=commit(link?value.c_str():"",profile.c_str(),false);
  return ok?"Профиль WireGuard сохранён. Нажмите «Подключить».":saveError;
}
String action(String& value,bool& ok){
  char cmd=value[0];value.remove(0,1);
  if(cmd==importOp)return load(value,ok);
  if(cmd==offOp||cmd==forgetOp){
    bool del=cmd==forgetOp;
    if(!commit(del?"":nullptr,del?"":nullptr,false))return saveError;
    stop();ok=true;return del?"Настройки VPN удалены.":"VPN выключен.";
  }
  if(!has("vpnProfile"))return "Сначала загрузите профиль WireGuard.";
  if(!enabled()&&!commit(nullptr,nullptr,true))return saveError;
  ok=start();
  return ok?"WireGuard · соединение подтверждено.":"Нет ответа WireGuard. Запросы OpenAI остановлены.";
}
void status(JsonDocument& d){
  d["vpnSource"]=has("vpnURL");d["vpnProfileSaved"]=has("vpnProfile");
  d["vpnState"]=enabled()?(ready?"up":"blocked"):"off";
  d["vpnNote"]=note;
}
}
