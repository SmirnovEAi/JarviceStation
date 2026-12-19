#pragma once
static const char PAGE[] PROGMEM=R"page(<!doctype html>
<html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Джарвис · ESP32</title><style>
*{box-sizing:border-box}body{margin:0;background:#eef3ed;color:#142e27;font:16px/1.45 system-ui,sans-serif}
main{max-width:820px;margin:auto;padding:24px 14px 60px}header,.row,form{display:flex;align-items:center;flex-wrap:wrap;gap:10px}header{justify-content:space-between}
h1{font-weight:650;letter-spacing:-.05em;font-size:36px;margin:0}h2,summary{font-size:20px;font-weight:600;margin:0}summary{cursor:pointer}
section,details{margin-top:16px;padding:20px;background:white;border:1px solid #d4e2d8;border-radius:19px}
small,p{display:block;color:#425b52;margin:8px 0 14px}button,input,select,textarea{font:inherit;border:1px solid #afc3ba;border-radius:10px;padding:10px 12px}
button{background:#116754;border-color:#116754;color:white;cursor:pointer}button.alt{background:#fff;color:#176958}button:disabled{opacity:.5;cursor:default}
label{flex:1 1 230px}input,textarea,select{display:block;color:inherit;width:100%;margin-top:4px;background:#fff}form button{align-self:flex-end}
#badge{background:#dce9e0;padding:5px 10px;border-radius:10px}#result{white-space:pre-wrap;overflow-wrap:anywhere}#error{color:#972c26}
</style></head><body><main><header><h1>Джарвис</h1><span id="badge">ESP32-C3</span></header>
<div id="error" role="alert"></div>
<section><h2>Команда</h2><form id="ask"><textarea id="cmd" rows="2" maxlength="1600" placeholder="Джарвис, проверка связи" required></textarea><button id="submit">Выполнить</button><button type="button" class="alt" data-op="stop">Стоп</button><button class="alt" type="button" id="test">Проверка связи</button></form>
<p id="result" role="status"></p><small>Джарвис · управление　 ДжарвисGPT · вопрос　 ДжарвисCode · ПК</small></section>
<section><h2>Wi-Fi</h2><p id="network">Читаю настройки…</p>
<div class="row"><button data-op="scan" id="scan" class="alt">Найти сети</button><span>2,4 ГГц</span></div>
<label>Найденные сети<select id="list"><option>Можно ввести имя вручную</option></select></label>
<form id="wifi" autocomplete="off"><label>Имя сети (SSID)<input id="ssid" required maxlength="32" autocapitalize="none" spellcheck="false"></label>
<label>Пароль Wi-Fi<input id="password" type="password" maxlength="63" autocomplete="new-password"></label><button id="join">Подключить</button></form>
<small id="networkInfo" role="status">Сеть Jarvice-C3 останется доступной для настройки.</small></section>
<section><h2>Звук</h2><p id="audio"></p><div class="row"><button class="alt" id="tone">Проверить выход I²S</button>
<button data-op="btScan" id="btScan">Найти Bluetooth-устройства</button><button data-op="btOff" class="alt" id="btOff">Отключить</button></div><div id="devices"></div>
<small>Микрофон INMP441 подключается отдельно. Удерживайте BOOT после запуска платы, говорите и отпустите для отправки в SpeechKit.</small></section>
<details><summary>Сервисы и ключи</summary><p id="services"></p><small>Укажите только изменяемые поля. Существующие ключи с платы не возвращаются. Облачные сервисы могут быть платными.</small>
<form id="keys" autocomplete="off"></form><p id="saved" role="status"></p></details></main>
<script>
const $=id=>document.getElementById(id);
const fields={speech:'Яндекс SpeechKit · API-ключ',music:'Яндекс Музыка · OAuth',OPENAI_API_KEY:'OpenAI · API-ключ',OPENAI_MODEL:'OpenAI · модель',SMARTBOARD_YANDEX_HOME_TOKEN:'Яндекс Дом · токен',YANDEX_TV_ID:'Яндекс ТВ · ID',HA_URL:'Home Assistant · HTTPS',HA_TOKEN:'Home Assistant · токен',SBER_TV_ENTITY:'Сбер ТВ · сущность',PC_URL:'ПК · HTTPS',PC_KEY:'ПК · ключ',SPOTIFY_ACCESS_TOKEN:'Spotify · токен',YOUTUBE_API_KEY:'YouTube · ключ',ANTHROPIC_API_KEY:'Claude · ключ',ANTHROPIC_MODEL:'Claude · модель'};
for(const [key,title] of Object.entries(fields)){const l=document.createElement('label'),input=document.createElement('input');input.name=key;input.type=/MODEL|URL|ENTITY|_ID/.test(key)?'text':'password';input.autocomplete='off';l.textContent=title;l.append(input);$('keys').append(l)}
const save=document.createElement('button');save.textContent='Сохранить';$('keys').append(save);
let networks='',peers='';
function render(d){
 $('badge').textContent='ESP32-C3 · '+(d.wifi?'в сети':'без Wi-Fi');
 $('network').textContent=d.wifi?d.wifi+' · '+d.ip:'Подключите плату к домашней сети';
 $('networkInfo').textContent=d.wifiNote || 'Сеть Jarvice-C3 останется доступной для настройки.';
 $('join').disabled=$('scan').disabled=d.connecting||d.scanning||d.busy;
 $('result').textContent=d.result||'';$('submit').disabled=d.busy;
 $('audio').textContent=d.bt?d.bt:'Для Bluetooth нужен внешний передатчик. Доступен выход I²S.';
 $('btScan').disabled=$('btOff').disabled=!d.bt;
 $('services').textContent='Заданы параметры · '+(d.services.map(k=>fields[k]).join(', ')||'нет');
 const names=JSON.stringify(d.networks);
 if(networks!==names){networks=names;$('list').replaceChildren(new Option('Выбрать сеть',''),...d.networks.map(n=>new Option(n,n)))}
 const rows=JSON.stringify(d.devices);
 if(rows!==peers){peers=rows;$('devices').replaceChildren();for(const item of d.devices){const b=document.createElement('button');b.textContent='Подключить '+item.name+' · '+item.id;b.onclick=()=>send({op:'btPair',id:item.id});$('devices').append(b)}}
}
async function send(body){
 try{const r=await fetch('/station',{method:'POST',headers:{'Content-Type':'application/json','X-SmartBoard':'1'},body:JSON.stringify(body),signal:typeof AbortSignal.timeout==='function'?AbortSignal.timeout(10000):undefined});
 const d=await r.json();if(!r.ok||!d.ok)throw Error(d.message||'Ошибка запроса');
 $('error').textContent='';render(d);return true
 }catch(e){$('error').textContent='Не удалось обновить панель. '+e.message;return false}
}
$('list').onchange=()=>{$('ssid').value=$('list').value};
$('wifi').onsubmit=async e=>{e.preventDefault();if(await send({op:'wifi',ssid:$('ssid').value,password:$('password').value}))$('password').value=''};
$('keys').onsubmit=async e=>{e.preventDefault();const values=Object.fromEntries([...new FormData(e.target)].filter(([,v])=>v.trim()));if(await send({op:'keys',values})){e.target.reset();$('saved').textContent='Сохранено на плате.'}};
const run=text=>send({op:'run',text});
$('ask').onsubmit=e=>{e.preventDefault();run($('cmd').value)};
$('test').onclick=()=>run('Джарвис, проверка связи');$('tone').onclick=()=>run('проверка звука');
for(const b of document.querySelectorAll('[data-op]'))b.onclick=()=>send({op:b.dataset.op});
async function poll(){if(!document.hidden)await send({op:'status'});setTimeout(poll,1600)}poll();
</script></body></html>)page";
