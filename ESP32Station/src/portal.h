#pragma once
#include <esp_https_server.h>
#include <ESPmDNS.h>
#include <lwip/sockets.h>

namespace portal {
httpd_handle_t web=nullptr, tls=nullptr;
bool mdns=false;
bool sameNet(uint32_t remote) {
  uint32_t mask=WiFi.subnetMask();
  return WiFi.status()==WL_CONNECTED && mask && ((remote^uint32_t(WiFi.localIP()))&mask)==0;
}
esp_err_t fail(httpd_req_t *req,const char *code) {
  httpd_resp_set_status(req,code);return httpd_resp_send(req,"",0);
}
bool admin(httpd_req_t *req) {
  char pass[220]={};
  if(httpd_req_get_hdr_value_str(req,"Authorization",pass,sizeof(pass))!=ESP_OK)return false;
  String cred=String("admin:")+ADMIN_PASSWORD;
  String value="Basic "+prefs::b64((uint8_t*)cred.c_str(),cred.length());
  if(value.length()!=strlen(pass))return false;
  unsigned diff=0;
  for(unsigned i=0;i<value.length();i++)diff|=value[i]^pass[i];
  return diff==0;
}
esp_err_t route(httpd_req_t* req) {
  socklen_t len;
  // IDF may use an IPv6 socket for IPv4-mapped connections.
  sockaddr_storage local={},remote={};
  int fd=httpd_req_to_sockfd(req);
  len=sizeof(local);if(getsockname(fd,(sockaddr*)&local,&len))return ESP_FAIL;
  len=sizeof(remote);if(getpeername(fd,(sockaddr*)&remote,&len))return ESP_FAIL;
  auto addr=[](sockaddr_storage& s)->uint32_t{
    if(s.ss_family==AF_INET)return ((sockaddr_in*)&s)->sin_addr.s_addr;
    if(s.ss_family==AF_INET6){uint32_t v;memcpy(&v,((uint8_t*)&((sockaddr_in6*)&s)->sin6_addr)+12,4);return v;}
    return 0;
  };
  bool ap=addr(local)==uint32_t(WiFi.softAPIP());
  bool secure=req->handle==tls;
  if(!ap && (!sameNet(addr(remote)) || addr(local)!=uint32_t(WiFi.localIP())))return fail(req,"403 Forbidden");
  char host[80]={};
  if(httpd_req_get_hdr_value_str(req,"Host",host,sizeof(host)))return fail(req,"400 Bad Request");
  String name(host);name.toLowerCase();int colon=name.indexOf(':');if(colon>=0)name.remove(colon);
  if(name!=IPAddress(addr(local)).toString() && name!="jarvice.local")return fail(req,"403 Forbidden");
  if(!ap && !secure){
    if(req->method!=HTTP_GET)return fail(req,"403 Forbidden");
    String url="https://"+name+"/";
    httpd_resp_set_hdr(req,"Location",url.c_str());
    return fail(req,"302 Found");
  }
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  httpd_resp_set_hdr(req,"X-Frame-Options","DENY");
  httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
  if(!admin(req)){
    httpd_resp_set_hdr(req,"WWW-Authenticate","Basic realm=\"Jarvice\"");
    return fail(req,"401 Unauthorized");
  }
  if(req->method==HTTP_GET){
    httpd_resp_set_type(req,"text/html; charset=utf-8");
    return httpd_resp_send(req,PAGE,strlen(PAGE));
  }
  char marker[4]={};
  if(httpd_req_get_hdr_value_str(req,"X-SmartBoard",marker,sizeof(marker)) || strcmp(marker,"1"))
    return fail(req,"403 Forbidden");
  size_t size=req->content_len;
  if(!size||size>7200)return fail(req,"413 Too Large");
  std::unique_ptr<char[]> data(new(std::nothrow) char[size+1]);if(!data)return fail(req,"503 Busy");
  size_t done=0;
  while(done<size){int n=httpd_req_recv(req,data.get()+done,size-done);if(n<=0)return ESP_FAIL;done+=n;}
  data[size]=0;
  httpd_resp_set_type(req,"application/json; charset=utf-8");
  String out=control(data.get());
  if(!out.length())return fail(req,"503 Busy");
  return httpd_resp_send(req,out.c_str(),out.length());
}
void bindRoutes(httpd_handle_t s){
  if(!s)return;
  httpd_uri_t h={};h.uri="/";h.method=HTTP_GET;h.handler=route;
  httpd_register_uri_handler(s,&h);
  h.uri="/station";h.method=HTTP_POST;httpd_register_uri_handler(s,&h);
}
void start(){
  httpd_config_t plain=HTTPD_DEFAULT_CONFIG();
  plain.stack_size=7168;plain.max_open_sockets=2;plain.lru_purge_enable=true;
  plain.recv_wait_timeout=3;
  if(httpd_start(&web,&plain)==ESP_OK)bindRoutes(web);
  httpd_ssl_config_t conf=HTTPD_SSL_CONFIG_DEFAULT();
  conf.httpd.ctrl_port=32769;conf.httpd.max_open_sockets=2;conf.httpd.recv_wait_timeout=3;
  conf.cacert_pem=(const uint8_t*)lanCert;conf.cacert_len=sizeof(lanCert);
  conf.prvtkey_pem=(const uint8_t*)lanKey;conf.prvtkey_len=sizeof(lanKey);
  if(httpd_ssl_start(&tls,&conf)==ESP_OK)bindRoutes(tls);
}
void tick(){
  static uint32_t retry=0;
  if(!mdns && WiFi.status()==WL_CONNECTED && int32_t(millis()-retry)>=0){
    retry=millis()+15000;
    if((mdns=MDNS.begin("jarvice")))MDNS.addService("https","tcp",443);
  }
}
}
