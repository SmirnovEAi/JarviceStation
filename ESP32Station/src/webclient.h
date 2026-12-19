#pragma once
#include <esp_http_client.h>
// Arduino ships a different header with the same name. Use IDF's built-in CA bundle.
extern "C" esp_err_t esp_crt_bundle_attach(void *conf);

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
  int code=0; String stamp,nonce,signature,googleKey;
  char buf[768]; int pos=0, last=0; size_t received=0;
  Https() {setTimeout(15000);}
  Https(const Https&)=delete;
  ~Https(){close();}
  void close(){if(client){esp_http_client_cleanup(client);client=nullptr;}}
  bool open(const String& url,const String& auth="",const uint8_t *data=nullptr,size_t length=0,
            const char *content="application/json", const char* extra=nullptr,bool claude=false,int (*pull)(uint8_t*)=nullptr) {
    if(!url.startsWith("https://") || time(nullptr)<1700000000 || WiFi.status()!=WL_CONNECTED) return false;
    esp_http_client_config_t conf={};
    conf.url=url.c_str(); conf.crt_bundle_attach=esp_crt_bundle_attach;
    conf.timeout_ms=18000; conf.disable_auto_redirect=true; conf.buffer_size=2048;conf.buffer_size_tx=4096;
    client=esp_http_client_init(&conf);
    if(!client) return false;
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
      esp_http_client_set_method(client,HTTP_METHOD_POST);
      esp_http_client_set_header(client,"Content-Type",content);
    }
    if(esp_http_client_open(client,length)!=ESP_OK) return false;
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
    code=esp_http_client_get_status_code(client);
    return code>=200 && code<300;
  }
  bool post(const String& url,const String& auth,const String& data,const char *type="application/json",bool claude=false){
    return open(url,auth,(const uint8_t*)data.c_str(),data.length(),type,nullptr,claude);
  }
  int take(uint8_t* bytes,size_t count){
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
  String error() { return code?String("Сервис вернул HTTP ")+code:"Нет защищённого соединения. Проверьте сеть и время."; }
};
inline String jsonString(JsonDocument &doc) {String s;serializeJson(doc,s);return s;}
