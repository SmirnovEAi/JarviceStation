// Isolated test sketch. No station code, credentials, Wi-Fi association or filesystem.
#include <Arduino.h>
#include <WiFi.h>
#include <lwip/sockets.h>
#include <mbedtls/platform_util.h>
#include "fixture.h"
static bool cancelled=false;
#include "vless_tls.h"
extern "C" esp_err_t esp_crt_bundle_set(const uint8_t*,size_t);
static volatile int listener=-1;
static volatile bool transfer=false;
static volatile bool closing=false,checking=false;

void relay(void*){
  uint8_t data[512];
  for(;;){
    int fd=accept(listener,nullptr,nullptr);
    if(fd<0){delay(5);continue;}
    transfer=true;
    int remain=0;
    while(!closing){
      int n=recv(fd,data,sizeof(data),MSG_DONTWAIT);
      if(n==0)break;
      if(n>0){
        Serial.printf("FRAME %d\n",n);
        Serial.write(data,n);
      }
      if(!remain && Serial.available()>=2){
        int high=Serial.read();remain=high*256+Serial.read();
      }
      if(remain&&Serial.available()){
        int take=std::min(remain,std::min(Serial.available(),int(sizeof(data))));
        int got=Serial.read(data,take);
        if(got>0){
          if(send(fd,data,got,0)!=got)break;
          remain-=got;
        }
      }
      delay(1);
    }
    close(fd);transfer=false;
  }
}
void setup(){
  Serial.setRxBufferSize(4096);Serial.begin(115200);
  WiFi.persistent(false);WiFi.mode(WIFI_STA);
  timeval now={fixture_epoch,0};settimeofday(&now,nullptr);
  listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  sockaddr_in a={};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(18443);
  if(listener<0||bind(listener,(sockaddr*)&a,sizeof(a))||listen(listener,1))return;
  xTaskCreate(relay,"fixture",4096,nullptr,2,nullptr);
}
void check(void*){
  closing=false;
  while(Serial.available())Serial.read();
  esp_crt_bundle_set(fixture_ca,sizeof(fixture_ca));
  subscription::Profile p;
  char url[]="vless://01234567-89ab-cdef-0123-456789abcdef@127.0.0.1:18443?type=tcp&security=tls&sni=proxy.test";
  bool parsed=vless::parse(url,p)==vless::Compatible;
  uint32_t initial=ESP.getFreeHeap();
  uint32_t after=0;
  bool linked=false,ok=false;
  Serial.println("BEGIN");
  {
    std::unique_ptr<vless::Connection> c(new vless::Connection);
    if(parsed)linked=c->connect(p,htonl(INADDR_LOOPBACK),"origin.test",false);
    after=ESP.getFreeHeap();
    const uint8_t body[]="fixture";
    if(linked&&c->http("origin.test","/ping","Bearer fixture",body,7,"text/plain",false)&&c->status==200){
      String received;
      uint8_t chunk[3];int n;
      while((n=c->read(chunk,sizeof(chunk)))>0)received.concat((char*)chunk,n);
      ok=n==0&&received=="test passed";
    }
  }
  closing=true;
  for(int i=0;transfer&&i<200;i++)delay(2);
  Serial.printf("DONE %d %d %u %u %u %u\n",linked,ok,initial,after,ESP.getMinFreeHeap(),uxTaskGetStackHighWaterMark(nullptr));
  checking=false;vTaskDelete(nullptr);
}
void loop(){
  if(!checking && Serial.available() && Serial.read()=='T'){
    checking=true;xTaskCreate(check,"check",16384,nullptr,1,nullptr);
    delay(1000);
  }
  delay(10);
}
