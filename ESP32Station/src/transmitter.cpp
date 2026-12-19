// Optional companion: classic ESP32-WROOM-32. PCM in over I2S, control over UART.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <driver/i2s.h>
#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_bt_device.h>
#include <esp_gap_bt_api.h>
#include <esp_a2dp_api.h>
#include <atomic>

struct Peer { uint8_t mac[6]; char name[52]; };
static Peer peers[9]={};
static int count=0;
static uint8_t selected[6]={};
static SemaphoreHandle_t guard;
static std::atomic<bool> scanning(false),ready(false),started(false);
static std::atomic<int> state(ESP_A2D_CONNECTION_STATE_DISCONNECTED);

static String address(const uint8_t *addr){
  char out[13];for(int i=0;i<6;i++)snprintf(out+i*2,3,"%02X",addr[i]);return String(out);
}

static void gap(esp_bt_gap_cb_event_t e,esp_bt_gap_cb_param_t *p) {
  if(e==ESP_BT_GAP_DISC_STATE_CHANGED_EVT)scanning=p->disc_st_chg.state==ESP_BT_GAP_DISCOVERY_STARTED;
  if(e==ESP_BT_GAP_DISC_RES_EVT){
    auto &r=p->disc_res;
    char name[52]={};
    for(int i=0;i<r.num_prop;i++){
      auto &a=r.prop[i];auto data=(uint8_t*)a.val;
      if(a.type==ESP_BT_GAP_DEV_PROP_BDNAME)memcpy(name,data,std::min(51,a.len));
      if(a.type==ESP_BT_GAP_DEV_PROP_EIR){
        uint8_t n=0;uint8_t* text=esp_bt_gap_resolve_eir_data(data,ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME,&n);
        if(text)memcpy(name,text,std::min(51,int(n)));
      }
    }
    if(!name[0])return;
    xSemaphoreTake(guard,portMAX_DELAY);
    int i=0;while(i<count && memcmp(r.bda,peers[i].mac,6))i++;
    if(i<9){memcpy(peers[i].mac,r.bda,6);memcpy(peers[i].name,name,52);if(i==count)++count;}
    xSemaphoreGive(guard);
  }
  if(e==ESP_BT_GAP_CFM_REQ_EVT || e==ESP_BT_GAP_PIN_REQ_EVT){
    uint8_t *addr=e==ESP_BT_GAP_CFM_REQ_EVT?p->cfm_req.bda:p->pin_req.bda;
    xSemaphoreTake(guard,portMAX_DELAY);
    bool accept=!memcmp(addr,selected,6) && state.load()!=ESP_A2D_CONNECTION_STATE_DISCONNECTED;
    xSemaphoreGive(guard);
    if(e==ESP_BT_GAP_CFM_REQ_EVT)esp_bt_gap_ssp_confirm_reply(addr,accept);
    else{
      esp_bt_pin_code_t pin={'0','0','0','0'};
      esp_bt_gap_pin_reply(addr,accept && !p->pin_req.min_16_digit,4,pin);
    }
  }
}
static void a2dp(esp_a2d_cb_event_t e,esp_a2d_cb_param_t *p){
  switch(e){
    case ESP_A2D_PROF_STATE_EVT:ready=p->a2d_prof_stat.init_state==ESP_A2D_INIT_SUCCESS;break;
    case ESP_A2D_CONNECTION_STATE_EVT:
      state=p->conn_stat.state;
      if(state!=ESP_A2D_CONNECTION_STATE_CONNECTED)started=false;
      break;
    case ESP_A2D_AUDIO_STATE_EVT:started=p->audio_stat.state==ESP_A2D_AUDIO_STATE_STARTED;break;
    case ESP_A2D_MEDIA_CTRL_ACK_EVT:
      if(p->media_ctrl_stat.cmd==ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY &&
         p->media_ctrl_stat.status==ESP_A2D_MEDIA_CTRL_ACK_SUCCESS)esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_START);
      break;
    default:break;
  }
}
static int32_t pcm(uint8_t* data,int32_t len){
  if(!data||len<=0)return 0;
  size_t got=0;
  i2s_read(I2S_NUM_0,data,len,&got,0);
  memset(data+got,0,len-got);
  return len;
}
void setup(){
  Serial2.begin(115200,SERIAL_8N1,32,33);
  guard=xSemaphoreCreateMutex();
  i2s_config_t cfg={};cfg.mode=(i2s_mode_t)(I2S_MODE_SLAVE|I2S_MODE_RX);
  cfg.sample_rate=44100;cfg.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format=I2S_CHANNEL_FMT_RIGHT_LEFT;cfg.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  cfg.dma_buf_count=12;cfg.dma_buf_len=256;
  i2s_pin_config_t pins={};pins.bck_io_num=26;pins.ws_io_num=25;pins.data_in_num=22;
  pins.mck_io_num=pins.data_out_num=I2S_PIN_NO_CHANGE;
  if(!guard || i2s_driver_install(I2S_NUM_0,&cfg,0,nullptr)!=ESP_OK ||
      i2s_set_pin(I2S_NUM_0,&pins)!=ESP_OK || !btStart() || esp_bluedroid_init()!=ESP_OK ||
      esp_bluedroid_enable()!=ESP_OK)return;
  esp_bt_dev_set_device_name("Jarvice Audio");
  esp_bt_io_cap_t io=ESP_BT_IO_CAP_NONE;
  esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE,&io,sizeof(io));
  esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE,ESP_BT_NON_DISCOVERABLE);
  esp_bt_gap_register_callback(gap);esp_a2d_register_callback(a2dp);
  esp_a2d_source_register_data_callback(pcm);esp_a2d_source_init();
}
void receive(String msg){
  msg.trim();
  if(msg=="SCAN" && !scanning && state==ESP_A2D_CONNECTION_STATE_DISCONNECTED){
    xSemaphoreTake(guard,portMAX_DELAY);count=0;xSemaphoreGive(guard);
    scanning=esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY,8,0)==ESP_OK;
  }else if(msg=="OFF"){
    if(scanning)esp_bt_gap_cancel_discovery();
    if(state!=ESP_A2D_CONNECTION_STATE_DISCONNECTED)esp_a2d_source_disconnect(selected);
  }else if(msg.startsWith("PAIR ") && state==ESP_A2D_CONNECTION_STATE_DISCONNECTED){
    bool found=false;
    xSemaphoreTake(guard,portMAX_DELAY);
    for(int i=0;i<count;i++)if(msg.substring(5)==address(peers[i].mac)){
      memcpy(selected,peers[i].mac,6);found=true;break;
    }
    xSemaphoreGive(guard);
    if(!found)return;
    if(scanning)esp_bt_gap_cancel_discovery();
    state=ESP_A2D_CONNECTION_STATE_CONNECTING;
    if(esp_a2d_source_connect(selected)!=ESP_OK)state=ESP_A2D_CONNECTION_STATE_DISCONNECTED;
  }
}
void loop(){
  if(!ready){delay(50);return;}
  static String msg;static uint32_t last=0;
  while(Serial2.available()){
    char c=Serial2.read(); if(c=='\n'){receive(msg);msg="";}else if(msg.length()<28)msg+=c;
  }
  if(millis()-last>1200){
    last=millis();int current=state.load();
    if(current==ESP_A2D_CONNECTION_STATE_CONNECTED && !started)esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY);
    DynamicJsonDocument data(1800);data["sender"]=1;
    data["state"]=scanning?"Поиск Bluetooth…":started?"Bluetooth · аудиоканал открыт":
      current==ESP_A2D_CONNECTION_STATE_CONNECTED?"Устройство подключено":
      current==ESP_A2D_CONNECTION_STATE_CONNECTING?"Подключение…":"Передатчик готов";
    auto items=data.createNestedArray("items");
    xSemaphoreTake(guard,portMAX_DELAY);
    for(int i=0;i<count;i++){auto item=items.createNestedObject();item["id"]=address(peers[i].mac);item["name"]=peers[i].name;}
    xSemaphoreGive(guard);
    serializeJson(data,Serial2);Serial2.println();
  }
  delay(5);
}
