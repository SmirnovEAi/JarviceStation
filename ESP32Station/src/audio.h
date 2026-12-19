#pragma once
#include <driver/i2s.h>
#include <libhelix-mp3/mp3dec.h>
namespace audio {
constexpr int clockPin=4, wordPin=5, outPin=6,inPin=7;
constexpr int rate=44100;
constexpr auto port=I2S_NUM_0;
bool installed=false;
int16_t samples[512];size_t used=0;
int fraction=0,volume=16;
void end(){
  if(installed){ i2s_driver_uninstall(port); installed=false; }
  used=0; fraction=0;
}
bool start(bool mic=false) {
  end();
  i2s_config_t config={};
  config.mode=(i2s_mode_t)(I2S_MODE_MASTER|(mic?I2S_MODE_RX:I2S_MODE_TX));
  config.sample_rate=mic?16000:rate;
  config.bits_per_sample=mic?I2S_BITS_PER_SAMPLE_32BIT:I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format=mic?I2S_CHANNEL_FMT_ONLY_LEFT:I2S_CHANNEL_FMT_RIGHT_LEFT;
  config.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  config.dma_buf_count=6; config.dma_buf_len=192; config.tx_desc_auto_clear=true;
  if (i2s_driver_install(port,&config,0,nullptr)!=ESP_OK) return false;
  installed=true;
  i2s_pin_config_t pins={};
  pins.mck_io_num=I2S_PIN_NO_CHANGE; pins.bck_io_num=clockPin; pins.ws_io_num=wordPin;
  pins.data_out_num=mic?I2S_PIN_NO_CHANGE:outPin;
  pins.data_in_num=mic?inPin:I2S_PIN_NO_CHANGE;
  if(i2s_set_pin(port,&pins)!=ESP_OK){end();return false;}
  return true;
}
bool flush(){
  size_t written=0, bytes=used*sizeof(int16_t);
  if(!cancelled && used)links::publish(samples,used);
  used=0;
  return !bytes || (i2s_write(port,samples,bytes,&written,pdMS_TO_TICKS(1000))==ESP_OK && written==bytes);
}
bool frame(int left,int right,int hz) {
  if(cancelled || hz<8000 || hz>48000) return false;
  fraction+=rate;
  while(fraction>=hz){
    fraction-=hz;
    samples[used++]=left*volume/100;
    samples[used++]=right*volume/100;
    if(used==512 && !flush()) return false;
  }
  return true;
}
struct Output {
  bool ok=start();
  ~Output(){ if(ok && !cancelled){flush();links::flushBurst();delay(35);} links::fill=0;end(); }
};
String tone() {
  Output out;
  if(!out.ok) return "Ошибка I²S";
  for(int i=0;i<16000 && !cancelled;++i) {
    int16_t v=9000*sin(2*PI*620*i/rate);
    if(!frame(v,v,rate))break;
  }
  return "Тестовый сигнал передан на выбранные выходы и I²S.";
}
bool speech(Https& http){
  Output out; if(!out.ok) return false;
  uint8_t block[769]; int carry=0, count=0;
  while(!cancelled) {
    int n=http.take(block+carry,768);
    if(n<0) return false;
    if(!n)break;
    n+=carry;
    for(int j=1;j<n;j+=2){
      int16_t v=block[j-1]|(block[j]<<8);
      if(!frame(v,v,16000)) return false;
      count++;
    }
    carry=n&1; if(carry) block[0]=block[n-1];
  }
  return count>0 && !carry && !cancelled;
}
bool mp3(Https& http) {
  Output out; if(!out.ok) return false;
  prefs::Ptr data(new(std::nothrow) uint8_t[4096]);
  std::unique_ptr<int16_t[]> pcm(new(std::nothrow) int16_t[2304]);
  if(!data || !pcm)return false;
  HMP3Decoder decoder=MP3InitDecoder();
  if(!decoder) return false;
  int available=0, played=0, bad=0;
  bool eof=false,ok=true;
  while(!cancelled && bad<128){
    if(!eof && available<2048) {
      int n=http.take(data.get()+available,4096-available);
      if(n<0){ok=false;break;}
      if(!n)eof=true;
      available+=n;
      if(!eof && available<2048)continue;
    }
    if(available<4)break;
    int sync=MP3FindSyncWord(data.get(),available);
    if(sync<0)sync=available-1;
    if(sync>0){available-=sync;memmove(data.get(),data.get()+sync,available);bad++;continue;}
    uint8_t *cursor=data.get();
    int left=available;
    int err=MP3Decode(decoder,&cursor,&left,pcm.get(),0);
    int consumed=std::max(1,available-left);
    if(consumed>available){ok=false;break;}
    available-=consumed;
    memmove(data.get(),data.get()+consumed,available);
    if(err){bad++;continue;}
    MP3FrameInfo info; MP3GetLastFrameInfo(decoder,&info);
    if(info.outputSamps>2304 || (info.nChans!=1 && info.nChans!=2)){ok=false;break;}
    for(int i=0;i<info.outputSamps;i+=info.nChans){
      if(!frame(pcm[i],pcm[i+info.nChans-1],info.samprate)){ok=false;break;}
    }
    if(!ok)break;
    ++played;bad=0;
    if(!(played%12))delay(1);
  }
  MP3FreeDecoder(decoder);
  return played && ok && eof && bad<128 && !cancelled;
}
}
