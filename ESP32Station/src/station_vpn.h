#pragma once
#include "vpn_ping.h"
namespace tunnel {
String note;
constexpr char importOp=8,connectOp=9,offOp=10,forgetOp=11,bootOp=12,pingOp=13;
bool commit(const char *url,const char *codes,bool on,const char *filter=nullptr,const char *kinds=""){
  xSemaphoreTake(guard,portMAX_DELAY);
  DynamicJsonDocument next(8500);
  bool oldBank=bank();
  bool ok=next.set(prefs::values);
  if(ok){
    if(url)next["vpnURL"]=String(url);
    if(codes){
      next["vpnProfile"]="";next["vpnKinds"]=String(kinds);next["vpnCodes"]=String(codes);next["vpnBank"]=!oldBank;
      if(!subscription::includes(codes,region()))next["vpnRegion"]="";
    }
    if(filter)next["vpnRegion"]=String(filter);
    next["vpnOn"]=on;
    ok=prefs::save(next);
    if(ok && codes)memset(pingMs,0,sizeof(pingMs));
  }
  if(ok && codes){
    LittleFS.remove(bankFile(oldBank));
    if(!*codes)LittleFS.remove(bankFile(!oldBank));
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
  if(!link && (value.startsWith("http")||value.length()>maxManual))return "Проверьте ссылку HTTPS.";
  prefs::Ptr buffer;
  if(link){
    String err=fetch(value,buffer);
    if(err.length()){
      if(!cancelled && !nodes() && !has("vpnURL") && !commit(value.c_str(),nullptr,false))return saveError;
      return "VPN · "+err;
    }
  }
  if(!prefs::mounted)return saveError;
  File file=LittleFS.open(bankFile(!bank()),"w");
  if(!file)return saveError;
  char codes[2*maxNodes+1]={},kinds[maxNodes+1]={};
  vless::Report report;
  auto status=subscription::catalog(link?(char*)buffer.get():value.begin(),
    [&](unsigned i,const Profile& p,const char* cc){
      memcpy(codes+2*i,cc,2);kinds[i]=p.vless()?'V':'W';return writeNode(file,i,p);
    },&report);
  file.close();buffer.reset();
  if(cancelled||status!=Parsed || !verifyBank(strlen(codes)/2)){
    LittleFS.remove(bankFile(!bank()));
    if(status==Unsupported||status==BadProfile){
      if(report.n[vless::Reality])return "В подписке VLESS с REALITY. Нужен VLESS TCP + TLS без Vision или WireGuard.";
      if(report.n[vless::Vision])return "VLESS с flow/Vision не поддерживается. Нужен TCP + TLS без flow.";
      if(report.n[vless::Transport])return "Транспорт VLESS не поддерживается. Нужен TCP (raw) + TLS.";
      if(report.n[vless::Security])return "Для VLESS обязателен TLS с проверкой сертификата.";
      if(report.n[vless::Invalid])return "Проверьте UUID, адрес, порт и имя сервера TLS (SNI) в ссылке VLESS.";
      if(status==Unsupported)return "Не найдено совместимых серверов. Нужны ссылки vless:// TCP + TLS или WireGuard.";
    }
    if(status==WebPage)return "Сервер вернул страницу. Нужна прямая ссылка на профиль.";
    if(status==TooMany)return "В списке больше 32 совместимых серверов VPN.";
    if(status==WriteError||status==Parsed)return saveError;
    return "Нет подходящих серверов VLESS TCP + TLS или WireGuard IPv4.";
  }
  ok=commit(link?value.c_str():"",codes,false,nullptr,kinds);
  if(!ok){LittleFS.remove(bankFile(!bank()));return saveError;}
  String msg=String("Сохранено серверов VPN — ")+nodes()+".";
  if(report.skipped())msg+=String(" Пропущено несовместимых VLESS — ")+report.skipped()+".";
  return msg;
}
String fastest(const char *filter,bool probe,bool& ok){
  Sample all[maxNodes];
  if(!probe)stop();
  progress("Проверяю задержку серверов…");
  if(!measure(all,filter))return "Не удалось проверить серверы.";
  int first=subscription::nextBest(all,nodes(),0);
  if(first<0)return "Нет доступных адресов. Проверьте DNS и страну.";
  if(probe){
    ok=true;
    return all[first].received?"Пинг измерен. При подключении проверю серверы заново.":"Серверы не ответили на ICMP. При подключении проверю VPN.";
  }
  uint32_t tried=0;
  while(!cancelled){
    int i=subscription::nextBest(all,nodes(),tried);
    if(i<0)break;
    tried|=1u<<i;
    Sealed node;
    if(!node.load(i))return "Не удалось прочитать профиль.";
    const bool proxy=node.data.vless();
    const char *protocol=proxy?"VLESS":"WireGuard";
    progress(String("Проверяю ")+protocol+" · сервер №"+(i+1));
    bool verified=false;
    if(proxy){
      portal::pauseTLS();
      std::unique_ptr<vless::Connection> test(new(std::nothrow) vless::Connection);
      verified=test && test->connect(node.data,all[i].ip,"api.openai.com",true);
      test.reset();
      portal::resumeTLS();
      if(verified){
        proxyIP=all[i].ip;stationIP=WiFi.localIP();proxyMode=true;ready=true;
      }
    }else verified=dial(node.data,all[i].ip,nodes()==1?10500:4800);
    if(verified){
      connectedNode=i;ok=true;
      String info=String(protocol)+" · сервер №"+(i+1);
      if(all[i].received)return info+" · "+all[i].score()+" мс.";
      return info+" · подключён без ответа ICMP.";
    }
  }
  return "Не удалось подтвердить VPN. Прямые запросы OpenAI заблокированы.";
}
String action(String& value,bool& ok){
  char cmd=value[0];value.remove(0,1);
  if(cmd==importOp)return load(value,ok);
  if(cmd==offOp||cmd==forgetOp){
    bool del=cmd==forgetOp;
    if(!commit(del?"":nullptr,del?"":nullptr,false,del?"":nullptr))return saveError;
    stop();ok=true;return del?"Настройки VPN удалены.":"VPN выключен.";
  }
  if(!nodes())return "Сначала загрузите список VPN.";
  bool probe=cmd==pingOp;
  char filter[3]={};
  const char* requested=cmd==bootOp?region():value.c_str();
  if(*requested && !subscription::code(requested))return "Проверьте страну VPN.";
  strcpy(filter,requested);
  if(!subscription::includes(locations(),filter))return "Выбранной страны нет в списке.";
  // A preview of a different country must not redirect an active tunnel on reboot.
  if(!(probe && enabled()) && ((!probe&&!enabled()) || strcmp(filter,region())) &&
     !commit(nullptr,nullptr,!probe,filter))return saveError;
  String message=fastest(filter,probe,ok);
  if(!probe)lastAttempt=millis();
  return message;
}
void status(JsonDocument& d){
  d["vpnSource"]=has("vpnURL");d["vpnProfileSaved"]=nodes()>0;
  d["vpnState"]=enabled()?(ready?"up":"blocked"):"off";
  d["vpnNote"]=note;
  d["vpnRegion"]=region();d["vpnCountries"]=locations();
  d["vpnKinds"]=prefs::values["vpnKinds"]|"";
  d["vpnActive"]=ready?connectedNode.load():-1;
  auto list=d.createNestedArray("vpnPing");
  for(unsigned i=0;i<nodes();i++)list.add(pingMs[i]);
}
}
