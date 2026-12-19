#pragma once
// Store only bounded numerical event types. Never accept arbitrary log messages.
namespace events {
enum Event:uint8_t {Boot,Config,ChatImport,ChatLogin,ChatLogout,ChatRefresh,ChatCheck,
  Voice,Assistant,PC,Audio,Home,TV,Spotify,YouTube,Claude,Check,Stop,Unknown,MusicCheck,Alice,Vpn,Count};
static const char *const labels[]={"Запуск","Настройки сервисов","Перенос ChatGPT","Вход ChatGPT","Выход ChatGPT",
  "Обновление ChatGPT","Проверка ChatGPT","Голос","ДжарвисGPT","ПК / Codex","Аудио","Яндекс Дом","ТВ",
  "Spotify","YouTube Music","Claude","Проверка связи","Стоп","Команда","Проверка Яндекс Музыки","Алиса AI","VPN"};
enum Phase:uint8_t {Started,Done,Failed};
struct Entry {uint32_t epoch;uint8_t kind,phase;};
constexpr unsigned limit=24;
Entry entries[limit]={};
unsigned next=0,size=0;
const char *path="/station-events.bin";
void begin(){
  if(!prefs::mounted || !LittleFS.exists(path))return;
  File f=LittleFS.open(path,"r");
  if(!f || f.size()!=sizeof(entries)+2)return;
  next=f.read();size=f.read();
  if(next>=limit || size>limit || f.read((uint8_t*)entries,sizeof(entries))!=sizeof(entries))next=size=0;
}
void add(Event type,Phase phase){
  entries[next]={uint32_t(time(nullptr)),uint8_t(type),uint8_t(phase)};
  next=(next+1)%limit;size=std::min(limit,size+1);
}
bool save(){
  if(!prefs::mounted)return false;
  File f=LittleFS.open("/events.tmp","w");
  if(!f || f.write(uint8_t(next))!=1 || f.write(uint8_t(size))!=1 ||
    f.write((uint8_t*)entries,sizeof(entries))!=sizeof(entries))return false;
  f.close();return LittleFS.rename("/events.tmp",path);
}
bool clear(){
  if(!prefs::mounted || (LittleFS.exists(path) && !LittleFS.remove(path)))return false;
  if(LittleFS.exists("/events.tmp"))LittleFS.remove("/events.tmp");
  size=next=0;memset(entries,0,sizeof(entries));return true;
}
void exportList(JsonDocument& d){
  auto list=d.createNestedArray("events");
  for(unsigned n=0;n<size;n++){
    auto &e=entries[(next+limit-n-1)%limit];if(e.kind>=Count || e.phase>Failed)continue;
    auto row=list.createNestedArray();row.add(e.epoch);row.add(labels[e.kind]);row.add(e.phase);
  }
}
Event route(commands::Kind k){
  switch(k){
    case commands::Gpt:return Assistant;
    case commands::Claude:return Claude;
    case commands::Code:case commands::Computer:case commands::Wake:return PC;
    case commands::Test:case commands::Next:case commands::Music:return Audio;
    case commands::TV:return TV;
    case commands::Home:return Home;
    case commands::YouTube:return YouTube;
    case commands::Spotify:case commands::SpotifyPlay:return Spotify;
    case commands::Check:return Check;
    case commands::Stop:return Stop;
    default:return Unknown;
  }
}
}
