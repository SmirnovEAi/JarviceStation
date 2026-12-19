#pragma once
#include "vless.h"
#include <esp_tls.h>
#include <mbedtls/ssl.h>
#include <http_parser.h>

// Use the IDF CA bundle, not the identically named Arduino header.
extern "C" esp_err_t esp_crt_bundle_attach(void *conf);
namespace vless {
// Per-request connection. The proxy sees a VLESS destination and TLS records.
// Only the inner, separately authenticated connection carries HTTP and credentials.
struct Connection {
  esp_tls_t *outer=nullptr;
  mbedtls_ssl_context inner;
  mbedtls_ssl_config config;
  Reply reply;
  http_parser parser{};
  http_parser_settings handlers{};
  uint8_t block[768];
  size_t offset=0,count=0;
  int status=0;
  bool complete=false;
  uint32_t start=0,limit=0;

  Connection(){
    mbedtls_ssl_init(&inner);
    mbedtls_ssl_config_init(&config);
  }
  Connection(const Connection&)=delete;
  ~Connection(){
    mbedtls_ssl_free(&inner);
    mbedtls_ssl_config_free(&config);
    if(outer)esp_tls_conn_destroy(outer);
    mbedtls_platform_zeroize(block,sizeof(block));
  }
  bool live()const{return !cancelled && millis()-start<limit;}
  static int randomBytes(void*,unsigned char* p,size_t len){
    esp_fill_random(p,len);return 0;
  }
  static int transmit(void* ptr,const unsigned char *p,size_t len){
    auto &c=*static_cast<Connection*>(ptr);
    if(!c.live())return MBEDTLS_ERR_SSL_TIMEOUT;
    int n=esp_tls_conn_write(c.outer,p,std::min(len,size_t(4096)));
    return n>0?n:MBEDTLS_ERR_SSL_INTERNAL_ERROR;
  }
  static int receive(void *ptr,unsigned char *p,size_t len){
    auto &c=*static_cast<Connection*>(ptr);
    while(!c.reply.done()){
      uint8_t b;
      if(!c.live()||esp_tls_conn_read(c.outer,&b,1)!=1||!c.reply.accept(b))
        return MBEDTLS_ERR_SSL_INVALID_RECORD;
    }
    if(!c.live())return MBEDTLS_ERR_SSL_TIMEOUT;
    int n=esp_tls_conn_read(c.outer,p,len);
    return n>=0?n:MBEDTLS_ERR_SSL_INTERNAL_ERROR;
  }
  bool connect(const subscription::Profile &p,uint32_t ip,const char *target,bool probe){
    if(!p.vless() || !ip || cancelled || (strcmp(target,"api.openai.com")&&strcmp(target,"auth.openai.com")))return false;
    start=millis();limit=probe?14000:30000;
    outer=esp_tls_init();
    if(!outer)return false;
    String address=IPAddress(ip).toString();
    esp_tls_cfg_t cfg={};
    cfg.common_name=p.serverName;
    cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.timeout_ms=probe?6000:18000;
    if(esp_tls_conn_new_sync(address.c_str(),address.length(),p.port,&cfg,outer)!=1 ||
       mbedtls_ssl_get_verify_result(&outer->ssl)!=0 || !live())return false;
    uint8_t header[64];
    size_t n=request(header,sizeof(header),p.uuid,target);
    int written=n?transmit(this,header,n):-1;
    mbedtls_platform_zeroize(header,sizeof(header));
    if(written!=int(n))return false;
    if(mbedtls_ssl_config_defaults(&config,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT))
      return false;
    mbedtls_ssl_conf_rng(&config,randomBytes,nullptr);
    mbedtls_ssl_conf_min_version(&config,MBEDTLS_SSL_MAJOR_VERSION_3,MBEDTLS_SSL_MINOR_VERSION_3);
    mbedtls_ssl_conf_authmode(&config,MBEDTLS_SSL_VERIFY_REQUIRED);
    if(esp_crt_bundle_attach(&config)!=ESP_OK || mbedtls_ssl_setup(&inner,&config) ||
       mbedtls_ssl_set_hostname(&inner,target))return false;
    mbedtls_ssl_set_bio(&inner,this,transmit,receive,nullptr);
    return !mbedtls_ssl_handshake(&inner) && reply.done() && !mbedtls_ssl_get_verify_result(&inner) && live();
  }
  bool writeAll(const uint8_t *p,size_t n){
    while(n&&live()){
      int w=mbedtls_ssl_write(&inner,p,std::min(n,size_t(2048)));
      if(w<=0)return false;
      p+=w;n-=w;
    }
    return n==0;
  }
  bool text(const char *s){return writeAll((const uint8_t*)s,strlen(s));}
  // Use the SDK's incremental HTTP/1.1 parser, including chunked SSE responses.
  static int headers(http_parser *p){
    auto &c=*static_cast<Connection*>(p->data);
    if(c.status||p->status_code<200||p->upgrade)return -1;
    c.status=p->status_code;return 0;
  }
  static int body(http_parser *p,const char *s,size_t n){
    auto &c=*static_cast<Connection*>(p->data);
    if(n>sizeof(c.block)-c.count)return -1;
    memmove(c.block+c.count,s,n);c.count+=n;return 0;
  }
  static int finish(http_parser *p){
    static_cast<Connection*>(p->data)->complete=true;return 0;
  }
  bool refill(){
    offset=count=0;
    if(complete||!live())return false;
    int n=mbedtls_ssl_read(&inner,block,sizeof(block));
    if(n<=0)return false;
    size_t used=http_parser_execute(&parser,&handlers,(const char*)block,n);
    return used==size_t(n) && HTTP_PARSER_ERRNO(&parser)==HPE_OK;
  }
  bool http(const char *target,const char *path,const String& authorization,
            const uint8_t *data,size_t len,const char *type,bool noLogging){
    if(!path||*path!='/'||strpbrk(path,"\r\n ")||strpbrk(authorization.c_str(),"\r\n")||(!data&&len))return false;
    start=millis();limit=100000;
    if(!text(data?"POST ":"GET ")||!text(path)||!text(" HTTP/1.1\r\nHost: ")||!text(target)||
       !text("\r\nConnection: close\r\nAccept-Encoding: identity\r\nUser-Agent: JarviceStation/2 (ESP32-C3)\r\n"))return false;
    if(authorization.length()&&(!text("Authorization: ")||!text(authorization.c_str())||!text("\r\n")))return false;
    if(noLogging&&!text("x-data-logging-enabled: false\r\n"))return false;
    if(data){
      char size[48];snprintf(size,sizeof(size),"\r\nContent-Length: %u\r\n",unsigned(len));
      if(!text("Content-Type: ")||!text(type)||!text(size))return false;
    }
    if(!text("\r\n") || (data&&!writeAll(data,len)))return false;
    http_parser_init(&parser,HTTP_RESPONSE);parser.data=this;
    handlers.on_headers_complete=headers;handlers.on_body=body;handlers.on_message_complete=finish;
    while(!status)if(!refill())return false;
    return true;
  }
  int read(uint8_t *dest,size_t len){
    while(offset==count){
      if(complete)return 0;
      if(!refill()){count=0;return -1;}
    }
    size_t n=std::min(len,count-offset);
    memcpy(dest,block+offset,n);offset+=n;return n;
  }
};
}
