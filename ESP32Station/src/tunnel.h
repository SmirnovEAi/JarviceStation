#pragma once
#include "vpn_profile.h"
#include <WireGuard-ESP32.h>
#include <lwip/sockets.h>
#include <lwip/ip.h>
extern "C" {
#include <lwip/priv/tcpip_priv.h>
#include "wireguardif.h"
#include "wireguard-platform.h"
int __real_lwip_connect(int,const struct sockaddr*,socklen_t);
}

namespace tunnel {
struct netif iface={};
struct ifreq dev={};
uint8_t index= WIREGUARDIF_INVALID_INDEX;
bool installed=false;
std::atomic<bool> ready(false);
uint32_t stationIP=0;
uint32_t proxyIP=0; // worker writes while busy, loop reads only while idle
std::atomic<bool> proxyMode(false);
std::atomic<int> connectedNode(-1);
uint32_t lastAttempt=0;
bool enabled(){return prefs::values["vpnOn"]==true;}
bool has(const char* key){return *(prefs::values[key]|"")!=0;}
enum Operation { Install,Remove,Check };
struct Call {
  tcpip_api_call_data base;
  Operation op;
  const subscription::Profile *profile;
  uint32_t ip,remote;
  uint8_t psk[32];
};
void cleanup(){
  if(!installed)return;
  if(index!=WIREGUARDIF_INVALID_INDEX){
    wireguardif_disconnect(&iface,index);wireguardif_remove_peer(&iface,index);
  }
  index=WIREGUARDIF_INVALID_INDEX;
  netif_set_down(&iface);wireguardif_shutdown(&iface);netif_remove(&iface);
  installed=false;
}
err_t inStack(tcpip_api_call_data *data){
  auto &c=*reinterpret_cast<Call*>(data);
  if(c.op==Check)return installed?wireguardif_peer_is_up(&iface,index,nullptr,nullptr):ERR_CONN;
  cleanup();
  if(c.op==Remove)return ERR_OK;
  const auto &p=*c.profile;
  wireguardif_init_data init={};
  init.private_key=p.secret;
  init.listen_port=0;
  ip4_addr_t local={c.ip},mask={0xffffffff},gateway={0};
  memset(&iface,0,sizeof(iface));
  if(!netif_add(&iface,&local,&mask,&gateway,&init,wireguardif_init,ip_input))return ERR_IF;
  installed=true;
  iface.mtu=p.mtu;
  netif_set_up(&iface);
  wireguardif_peer peer;
  wireguardif_peer_init(&peer);
  peer.public_key=p.peer;peer.preshared_key=*p.psk?c.psk:nullptr;
  ip_addr_set_ip4_u32(&peer.endpoint_ip,c.remote);
  ip_addr_set_ip4_u32(&peer.allowed_ip,0);
  ip_addr_set_ip4_u32(&peer.allowed_mask,0);
  peer.endport_port=p.port;peer.keep_alive=p.keep;
  if(wireguardif_add_peer(&iface,&peer,&index)!=ERR_OK||index==WIREGUARDIF_INVALID_INDEX||
     wireguardif_connect(&iface,index)!=ERR_OK||
     !netif_index_to_name(netif_get_index(&iface),dev.ifr_name)){
    cleanup();return ERR_IF;
  }
  // No change to netif_default. Only explicitly bound sockets enter this tunnel.
  return ERR_OK;
}
bool invoke(Operation op,const subscription::Profile *p=nullptr,uint32_t ip=0,uint32_t remote=0){
  Call call={};call.op=op;call.profile=p;call.ip=ip;call.remote=remote;
  size_t n=0;
  if(p && *p->psk && (mbedtls_base64_decode(call.psk,32,&n,(const uint8_t*)p->psk,44) || n!=32))return false;
  bool ok=tcpip_api_call(inStack,&call.base)==ERR_OK;
  mbedtls_platform_zeroize(call.psk,sizeof(call.psk));return ok;
}
bool up(){
  return stationIP && stationIP==uint32_t(WiFi.localIP()) && WiFi.status()==WL_CONNECTED && (proxyMode ? proxyIP!=0 : invoke(Check));
}
void stop(){
  ready=false;connectedNode=-1;proxyIP=stationIP=0;proxyMode=false;invoke(Remove);
}
bool dial(const subscription::Profile& p,uint32_t remote,uint32_t timeout){
  stop();
  IPAddress ip;
  if(!ip.fromString(p.local) ||
     !((uint32_t(ip)^uint32_t(WiFi.localIP()))&uint32_t(WiFi.subnetMask())) ||
     !remote || uint32_t(ip)==remote)return false;
  wireguard_platform_init();
  if(!invoke(Install,&p,ip,remote))return false;
  stationIP=WiFi.localIP();
  uint32_t started=millis();
  while(!cancelled && millis()-started<timeout){
    if(up()){ready=true;return true;}
    delay(100);
  }
  stop();return false;
}
// Only the command worker opens provider connections. Bind before the first
// SYN, fail closed on an unknown address family or unavailable interface.
bool binding=false,bound=false;
bool protect(const String& url){
  if(!enabled()||!subscription::route(url.c_str()))return true;
  if(proxyMode)return false;
  ready=up();
  if(!ready)return false;
  bound=false;binding=true;return true;
}
bool release(){
  bool ok=!binding||bound;binding=false;return ok;
}
}
extern "C" int __wrap_lwip_connect(int fd,const struct sockaddr* address,socklen_t len){
  if(xTaskGetCurrentTaskHandle()==worker && tunnel::binding){
    sockaddr_in src={};src.sin_family=AF_INET;
    src.sin_addr.s_addr=netif_ip4_addr(&tunnel::iface)->addr;
    if(!address || address->sa_family!=AF_INET || !tunnel::ready ||
       lwip_setsockopt(fd,SOL_SOCKET,SO_BINDTODEVICE,&tunnel::dev,sizeof(tunnel::dev)) ||
       lwip_bind(fd,(sockaddr*)&src,sizeof(src))){
      errno=ENETUNREACH;return -1;
    }
    tunnel::bound=true;
  }
  return __real_lwip_connect(fd,address,len);
}
