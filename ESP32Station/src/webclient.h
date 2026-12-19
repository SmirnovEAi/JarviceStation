#pragma once
#include <esp_http_client.h>
#include <esp_tls.h>
#include "vpn_ping.h"
#include "vless_tls.h"
namespace portal {
void reserve();void pauseTLS();void resumeTLS();
struct CloudAccess {
  CloudAccess(){pauseTLS();}
  ~CloudAccess(){resumeTLS();}
};
}
struct NetCheck {
  int stage=0,code=0,tls=0,flags=0,err=0;
  uint32_t heap=0,largest=0;
  void report(JsonDocument& d){
    auto n=d.createNestedArray("networkCheck");
    for(int v:{stage,code,tls,flags,err,int(heap),int(largest)})n.add(v);
  }
} netCheck;
inline esp_err_t traceConnection(esp_http_client_event_t* event){
  if(event->event_id==HTTP_EVENT_DISCONNECTED && event->data && netCheck.stage<4){
    esp_tls_get_and_clear_last_error((esp_tls_error_handle_t)event->data,&netCheck.tls,&netCheck.flags);
  }
  return ESP_OK;
}

String encodeText(const String& text) {
  static const char hex[]="0123456789ABCDEF";
  String result; result.reserve(text.length()*3);
  for(unsigned i=0;i<text.length();++i) {
    uint8_t b=text[i];
    if(isalnum(b)||b=='-'||b=='.'||b=='_') result+=char(b);
    else { result+='%'; result+=hex[b>>4]; result+=hex[b&15]; }
  }
  return result;
}

struct Https : Stream {
  esp_http_client_handle_t client=nullptr;
  std::unique_ptr<vless::Connection> proxy;
  bool vpnError=false;
  bool put=false,noLogging=false;int code=0; String stamp,nonce,signature,googleKey;
  char buf[768]; int pos=0, last=0; size_t received=0;
  Https() {setTimeout(15000);}
  Https(const Https&)=delete;
  ~Https(){close();}
  void close(){proxy.reset();if(client){esp_http_client_cleanup(client);client=nullptr;}}
  bool open(const String& url,const String& auth="",const uint8_t *data=nullptr,size_t length=0,
            const char *content="application/json", const char* extra=nullptr,bool claude=false,int (*pull)(uint8_t*)=nullptr) {
    netCheck=NetCheck();
    if(!url.startsWith("https://") || time(nullptr)<1700000000 || WiFi.status()!=WL_CONNECTED) return false;
    const bool protectedURL=subscription::route(url.c_str());
    if(protectedURL)portal::pauseTLS();
    portal::reserve();
    netCheck.heap=ESP.getFreeHeap();netCheck.largest=ESP.getMaxAllocHeap();netCheck.stage=1;
    if(protectedURL && tunnel::enabled() && tunnel::proxyMode){
      // Select the VLESS path before creating any ordinary HTTP client.
      const char *target=url.startsWith("https://auth.openai.com/")?"auth.openai.com":"api.openai.com";
      tunnel::Sealed node;
      const int selected=tunnel::connectedNode.load();
      if(!pull && !claude && tunnel::ready && tunnel::up() && selected>=0 && node.load(selected)){
        proxy.reset(new(std::nothrow) vless::Connection);
        if(proxy && proxy->connect(node.data,tunnel::proxyIP,target,false)){
          netCheck.stage=3;
          if(proxy->http(target,url.c_str()+8+strlen(target),auth,data,length,content,noLogging)){
            netCheck.stage=4;netCheck.code=code=proxy->status;
            return code>=200 && code<300;
          }
        }
      }
      // Never replay a partially delivered request, even on a new proxy.
      proxy.reset();vpnError=true;tunnel::ready=false;tunnel::lastAttempt=0;
      return false;
    }
    esp_http_client_config_t conf={};conf.event_handler=traceConnection;
    conf.user_agent="JarviceStation/2 (ESP32-C3)";conf.url=url.c_str(); conf.crt_bundle_attach=esp_crt_bundle_attach;
    conf.timeout_ms=18000; conf.disable_auto_redirect=true; conf.buffer_size=2048;conf.buffer_size_tx=std::max(size_t(3072),size_t(auth.length()+560));
    client=esp_http_client_init(&conf);
    if(!client) return false;
    if(noLogging && esp_http_client_set_header(client,"x-data-logging-enabled","false")!=ESP_OK)return false;
    if(signature.length()){
      esp_http_client_set_header(client,"X-Time",stamp.c_str());
      esp_http_client_set_header(client,"X-Nonce",nonce.c_str());
      esp_http_client_set_header(client,"X-Mac",signature.c_str());
    }
    if(googleKey.length())esp_http_client_set_header(client,"X-Goog-Api-Key",googleKey.c_str());
    if(claude){
      esp_http_client_set_header(client,"x-api-key",auth.c_str());
      esp_http_client_set_header(client,"anthropic-version","2023-06-01");
    }else if(auth.length()) esp_http_client_set_header(client,"Authorization",auth.c_str());
    if(extra) esp_http_client_set_header(client,"X-Yandex-Music-Client",extra);
    if(data || pull) {
      esp_http_client_set_method(client,put?HTTP_METHOD_PUT:HTTP_METHOD_POST);
      esp_http_client_set_header(client,"Content-Type",content);
    }
    netCheck.stage=2;
    if(!tunnel::protect(url)){vpnError=true;return false;}
    netCheck.code=esp_http_client_open(client,length);
    if(!tunnel::release()){vpnError=true;return false;}
    if(netCheck.code!=ESP_OK){netCheck.err=esp_http_client_get_errno(client);return false;}
    netCheck.stage=3;
    size_t done=0;
    prefs::Ptr chunk(pull?new(std::nothrow) uint8_t[2048]:nullptr);
    if(pull && !chunk)return false;
    while(done<length) {
      int amount=pull?pull(chunk.get()):std::min(size_t(2048),length-done);
      if(amount<=0 || size_t(amount)>length-done)return false;
      auto cursor=(const char*)(pull?chunk.get():data+done);
      while(amount>0){
        int n=esp_http_client_write(client,cursor,amount);
        if(n<=0)return false;
        cursor+=n;amount-=n;done+=n;
      }
    }
    if(esp_http_client_fetch_headers(client)<0) return false;
    code=esp_http_client_get_status_code(client);netCheck.code=code;netCheck.stage=4;
    return code>=200 && code<300;
  }
  bool post(const String& url,const String& auth,const String& data,const char *type="application/json",bool claude=false){
    return open(url,auth,(const uint8_t*)data.c_str(),data.length(),type,nullptr,claude);
  }
  int take(uint8_t* bytes,size_t count){
    if(proxy&&!cancelled)return proxy->read(bytes,count);
    return client && !cancelled ? esp_http_client_read(client,(char*)bytes,count) : -1;
  }
  int peek() override {
    if(pos>=last){
      if(received>=256000) return -1;
      last=take((uint8_t*)buf,sizeof(buf)); pos=0;
      if(last<=0) return -1;
      received+=last;
    }
    return uint8_t(buf[pos]);
  }
  int read() override { int c=peek();if(c>=0)++pos;return c; }
  int available() override {return std::max(last-pos,0);}
  size_t write(uint8_t) override {return 0;}
  void flush() override {}
  String loginError(){
    if(code!=400 && code!=401 && code!=403 && code!=429)return error();
    if(code==429)return "OpenAI ограничил частоту запросов. Повторите позже.";
    char text[1537];
    int n=take((uint8_t*)text,sizeof(text)-1);
    text[std::max(0,n)]=0;
    if(strstr(text,"unsupported_country_region_territory") || strstr(text,"country, region") ||
       strstr(text,"unsupported_country"))return "OpenAI отклонил регион сети платы (HTTP 403).";
    if(strstr(text,"invalid_grant") || strstr(text,"refresh_token_expired") || strstr(text,"refresh_token_reused") ||
       strstr(text,"refresh_token_invalidated"))return "Сессия недействительна. Повторите вход в ChatGPT.";
    if(strstr(text,"cf-chl-") || strstr(text,"Just a moment") || strstr(text,"challenge-platform"))
      return "OpenAI требует браузерную проверку. Обновление на плате отклонено (HTTP 403).";
    if(code==403)return "OpenAI отклонил обновление или вход (HTTP 403). Проверьте доступ аккаунта и сети.";
    return "Повторите вход в ChatGPT.";
  }
  String error() {
    if(vpnError)return "Нет соединения VPN. Прямой запрос остановлен.";
    if(code)return String("Сервис вернул HTTP ")+code;
    if(time(nullptr)<1700000000)return "Жду синхронизации времени для HTTPS.";
    if(WiFi.status()!=WL_CONNECTED)return "Нет подключения к Wi-Fi.";
    if(netCheck.heap && netCheck.heap<59000)return "Мало памяти для HTTPS. Закройте лишние вкладки станции.";
    return "Нет защищённого соединения. Проверьте доступ к сервису из сети платы.";
  }
};
inline String jsonString(JsonDocument &doc) {String s;serializeJson(doc,s);return s;}
