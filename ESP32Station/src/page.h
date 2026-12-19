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
.device{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:10px 0;border-bottom:1px solid #dfe8e3;overflow-wrap:anywhere}
.device input{width:22px;height:22px;margin:0;flex-shrink:0;accent-color:#116754}
h3{font-size:16px;margin:20px 0 8px}#routeError{color:#8c421c}input,textarea,select,label{min-width:0}#lan{overflow-wrap:anywhere}a{color:#116754}
</style></head><body><main><header><h1>Джарвис</h1><span id="badge">ESP32-C3</span></header>
<div id="error" role="alert"></div>
<section><h2>Команда</h2><form id="ask"><textarea id="cmd" rows="2" maxlength="1600" placeholder="Джарвис, проверка связи" required></textarea><button id="submit">Выполнить</button><button type="button" class="alt" data-op="stop">Стоп</button><button class="alt" type="button" id="test">Проверка связи</button></form>
<p id="result" role="status"></p><small>Джарвис · управление　 ДжарвисGPT · вопрос　 ДжарвисCode · ПК</small></section>
<section><h2>Wi-Fi</h2><p id="network">Читаю настройки…</p>
<div class="row"><button data-op="scan" id="scan" class="alt">Найти сети</button><span>2,4 ГГц</span></div>
<label>Найденные сети<select id="list"><option>Можно ввести имя вручную</option></select></label>
<form id="wifi" autocomplete="off"><label>Имя сети (SSID)<input id="ssid" required maxlength="32" autocapitalize="none" spellcheck="false"></label>
<label>Пароль Wi-Fi<input id="password" type="password" maxlength="63" autocomplete="new-password"></label><button id="join">Подключить</button></form>
<small id="networkInfo" role="status">Если домашняя сеть недоступна, через 25 секунд появится Jarvice-C3.</small></section>
<section id="connections"><h2>Подключения</h2>
<p id="lan"></p><p id="micStatus"></p>
<div class="row"><label>Название этого устройства<input id="nickname" maxlength="20" placeholder="Например, кухня"></label>
<button id="share" class="alt">Добавить динамики</button><button id="record">Разрешить микрофоны</button><button id="leave" class="alt" hidden>Отключить устройство</button></div>
<small id="localInfo">Разрешите звук на каждом телефоне или компьютере с этой страницы. Держите вкладку открытой. Для записи требуется разрешение браузера и защищённое соединение.</small>
<p id="bridgeNote"></p>
<h3>Микрофоны</h3><div id="inputs"></div>
<small>При включении микрофона фразы с голосом отправляются через ESP32 в Яндекс SpeechKit, включая речь до проверки имени. Обращение должно быть первым словом. Выбирается самая ранняя фраза с подтверждённым именем.</small>
<h3>Воспроизведение</h3><div id="outputs"></div>
<small>Можно выбрать несколько выходов. На телефоне Bluetooth часто выбирается в самой системе.</small>
<h3>Bluetooth</h3>
<form id="byname"><label>Название устройства<input id="btName" required maxlength="64" placeholder="Точное имя"></label><button>Подключить по имени</button></form>
<div id="paired"></div>
<small>Новые гарнитуры сначала сопрягите в настройках Bluetooth компьютера или телефона. После подключения выберите их входы и выходы выше. Отдельный передатчик WROOM поддерживает один выход.</small>
<div id="routeError" role="status"></div></section>
<section><h2>Выход платы</h2><p id="audio"></p><div class="row"><button class="alt" id="tone">Проверить звук</button>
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
 if(d.ip && $('lan').dataset.ip!==d.ip){
   $('lan').dataset.ip=d.ip;$('lan').textContent='Сайт ESP32 в Wi-Fi · ';
   const a=document.createElement('a');a.href='https://'+d.ip+'/';a.textContent=a.href;$('lan').append(a)
 }else if(!d.ip){$('lan').textContent='Подключите станцию к Wi-Fi.';$('lan').dataset.ip=''}
 $('badge').textContent='ESP32-C3 · '+(d.wifi?'в сети':'без Wi-Fi');
 $('network').textContent=d.wifi?d.wifi+' · '+d.ip:'Подключите плату к домашней сети';
 $('networkInfo').textContent=d.wifiNote || 'Если домашняя сеть недоступна, через 25 секунд появится Jarvice-C3.';
 $('join').disabled=$('scan').disabled=d.connecting||d.scanning||d.busy;
 $('result').textContent=d.result||'';$('submit').disabled=d.busy;
 $('audio').textContent=d.bt?d.bt:'Для прямого Bluetooth с C3 требуется передатчик. Bluetooth через Mac или телефон настраивается выше.';
 $('btScan').disabled=$('btOff').disabled=!d.bt;
 $('services').textContent='Заданы параметры · '+(d.services.map(k=>fields[k]).join(', ')||'нет');
 const names=JSON.stringify(d.networks);
 if(networks!==names){networks=names;$('list').replaceChildren(new Option('Выбрать сеть',''),...d.networks.map(n=>new Option(n,n)))}
 const rows=JSON.stringify(d.devices);
 if(rows!==peers){peers=rows;$('devices').replaceChildren();for(const item of d.devices){const b=document.createElement('button');b.textContent='Подключить '+item.name+' · '+item.id;b.onclick=()=>send({op:'btPair',id:item.id});$('devices').append(b)}}
}
async function send(body){
 try{const r=await fetch('/station',{method:'POST',headers:{'Content-Type':'application/json','X-SmartBoard':'1'},body:JSON.stringify(body),signal:typeof AbortSignal.timeout==='function'?AbortSignal.timeout(20000):undefined});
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
const msg=(s)=>$('routeError').textContent=s;
let graph='', endpoints=[];
async function post(data){
 const response=await fetch('/station',{method:'POST',headers:{'Content-Type':'application/json','X-SmartBoard':'1'},body:JSON.stringify(data),signal:AbortSignal.timeout?.(20000)});
 if(!response.ok)throw Error('HTTP '+response.status);
 const d=await response.json();if(!d.ok)throw Error(d.message||'Нет связи');return d
}
async function toggle(ep,on){
 if(ep.type==='i'&&on&&!confirm('Выбранный микрофон будет отправлять фразы с голосом в SpeechKit для поиска слова «Джарвис». Включить?')){graph='';return refresh()}
 try{
   if(ep.type==='w')await post({op:'btPair',id:ep.id});
   else await post({op:'route',node:ep.node,device:ep.id,enable:on});
   msg(ep.type==='b'||ep.type==='w'?'Запрос на подключение отправлен. Дождитесь появления аудиовыхода.':'Выбор сохранён на ESP32.');
 }catch(e){msg(e.message)}
 graph='';await refresh()
}
function renderPeers(d){
 $('micStatus').textContent=d.winner?'Последний ответивший микрофон · '+d.winner:'Выберите микрофоны и динамики в сети.';
 const key=JSON.stringify(d.nodes,(k,v)=>k==='frames'||k==='played'?undefined:v)+peers;if(graph===key)return;graph=key;endpoints=[];
 $('bridgeNote').textContent=d.nodes.map(n=>n.note?n.name+' · '+n.note:'').filter(Boolean).join(' · ');
 for(const name of ['inputs','outputs','paired'])$(name).replaceChildren();
 for(const n of d.nodes)for(const [id,label,type,active] of n.dev){
   const ep={node:n.id,id,label,type,active};endpoints.push(ep);
   const row=document.createElement('label');row.className='device';
   const title=document.createElement('span');title.textContent=label+' · '+n.name;
   const ctrl=document.createElement(type==='b'||type==='c'?'button':'input');
   if(type==='b'||type==='c'){
     ctrl.className='alt';ctrl.disabled=n.connecting===id;
     ctrl.textContent=type==='c'?'Подключено':ctrl.disabled?'Подключаю…':'Подключить';if(type==='c')ctrl.disabled=true;ctrl.onclick=()=>toggle(ep,true)
   }else{
     ctrl.type='checkbox';ctrl.checked=active;
     ctrl.onchange=()=>{ctrl.disabled=true;toggle(ep,ctrl.checked)}
   }
   row.append(title,ctrl);$(type==='i'?'inputs':type==='o'?'outputs':'paired').append(row)
 }
 for(const name of ['inputs','outputs','paired'])if(!$(name).children.length)$(name).textContent=name==='paired'?'Нет доступных сопряжённых устройств.':'Нет доступных устройств.';
}
async function refresh(){try{renderPeers(await post({op:'peers'}))}catch(e){msg(e.message)}}
$('byname').onsubmit=e=>{
 e.preventDefault();const q=$('btName').value.trim().toLowerCase();
 const choices=[...endpoints.filter(i=>i.type==='b'),...(peers?JSON.parse(peers):[]).map(x=>({id:x.id,label:x.name,type:'w'}))].filter(i=>i.label.toLowerCase()===q);
 if(choices.length===1)return toggle(choices[0],true);
 if(!choices.length && endpoints.some(i=>i.type!=='b'&&i.label.toLowerCase()===q))return msg('Устройство уже доступно. Отметьте его выше.');
 msg(choices.length?'Совпали несколько названий. Выберите устройство из списка.':'Устройство не найдено. Проверьте сопряжение и точное имя.')
};
const hex=n=>Array.from(crypto.getRandomValues(new Uint8Array(n)),b=>b.toString(16).padStart(2,'0')).join('');
let identity='',local=[],context=null,running=false,permission=false,browserNote='',cycle=0,paused=false;
const active=new Map(), recordings=new Map();
const localNote=s=>{$('localInfo').textContent=s};
const audioId=async s=>Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',new TextEncoder().encode(s))).slice(0,5),b=>b.toString(16).padStart(2,'0')).join('');
async function devices(){
 if(!running)return;
 const rows=await navigator.mediaDevices.enumerateDevices(),next=[];
 const sinks=rows.filter(r=>r.kind==='audiooutput'&&r.deviceId&&r.deviceId!=='default'&&r.deviceId!=='communications');
 if(!('setSinkId' in HTMLMediaElement.prototype)||!sinks.length)next.push({id:'ffff00',type:'o',label:'Системный выход',raw:''});
 for(const r of rows){
   const input=r.kind==='audioinput';
   if(input?(!permission||r.deviceId==='communications'||(r.deviceId==='default'&&rows.some(i=>i.kind==='audioinput'&&i.deviceId!=='default'&&i.deviceId!=='communications'))):(!sinks.includes(r)||!('setSinkId' in HTMLMediaElement.prototype)))continue;
   next.push({id:await audioId(r.kind+r.deviceId),type:input?'i':'o',label:(r.label||(input?'Микрофон':'Выход')).slice(0,32),raw:r.deviceId})
 }
 local=next.slice(0,8);cycle=0;
}
function stopDevice(id){
 const info=active.get(id);if(!info)return;
 info.source?.disconnect();info.node?.disconnect();info.stream?.getTracks().forEach(t=>t.stop());info.audio?.pause();info.sink?.disconnect();
 active.delete(id);recordings.delete(id)
}
function capture(id,buf){
 if(paused||!running)return;
 let level=0;for(const v of buf)level+=v*v;
 const loud=Math.sqrt(level/buf.length)>0.012;
 let rec=recordings.get(id);const now=performance.now();
 if(rec?.done && now-rec.start>18000){recordings.delete(id);rec=null}
 if(!rec){rec={pre:[],chunks:[],count:0,quiet:0};recordings.set(id,rec)}
 if(rec.done)return;
 if(!rec.cid){
   rec.pre.push(buf);if(rec.pre.length>5)rec.pre.shift();
   if(!loud)return;
   rec.start=now;rec.cid=crypto.getRandomValues(new Uint32Array(1))[0]||1;
   rec.chunks=rec.pre;rec.count=rec.chunks.length*buf.length;
 }else{rec.chunks.push(buf);rec.count+=buf.length}
 rec.quiet=loud?0:rec.quiet+buf.length;
 if(rec.count>=79000||rec.quiet>=5200){
   if(rec.count-rec.quiet<2800){recordings.delete(id);return}
   rec.done=new Int16Array(Math.min(80000,rec.count));let pos=0;
   for(const a of rec.chunks){if(pos>=rec.done.length)break;for(const x of a)if(pos<rec.done.length)rec.done[pos++]=Math.round(Math.max(-1,Math.min(1,x))*32767)}
   rec.chunks=[]
 }
}
async function activate(dev){
 if(dev.type==='o'){
   const sink=context.createMediaStreamDestination(), audio=new Audio();audio.srcObject=sink.stream;
   if(dev.raw)await audio.setSinkId(dev.raw);
   await audio.play();active.set(dev.id,{sink,audio,at:0});return
 }
 if(!permission||!running)return;
 const stream=await navigator.mediaDevices.getUserMedia({audio:{deviceId:dev.raw?{exact:dev.raw}:undefined,echoCancellation:true}});
 if(!running||!permission){stream.getTracks().forEach(t=>t.stop());return}
 try{
   const source=context.createMediaStreamSource(stream),node=new AudioWorkletNode(context,'jarviceCapture');
   node.port.onmessage=ev=>capture(dev.id,ev.data);
   source.connect(node).connect(context.destination);active.set(dev.id,{stream,node,source})
 }catch(e){stream.getTracks().forEach(t=>t.stop());throw e}
}
function play(data){
 const str=atob(data),bytes=Uint8Array.from(str,c=>c.charCodeAt(0)),pcm=new Int16Array(bytes.buffer);
 const sound=context.createBuffer(1,pcm.length,22050),out=sound.getChannelData(0);
 for(let i=0;i<pcm.length;i++)out[i]=pcm[i]/32768;
 for(const info of active.values())if(info.sink){
   const player=context.createBufferSource();player.buffer=sound;player.connect(info.sink);
   const now=context.currentTime;if(info.at<now||info.at>now+.9)info.at=now+.18;
   player.start(info.at);info.at+=sound.duration
 }
}
async function pump(session){
 let last=null,lost=0;
 while(running && session===identity){
   const req={op:'node',id:identity};
   if(cycle++%7===0||!last){req.name=$('nickname').value.trim().slice(0,20)||'Браузер';req.dev=local.map(d=>[d.id,d.label,d.type]);req.note=browserNote}
   req.voice=[];
   for(const [id,r] of recordings)if(r.cid){
     if(performance.now()-r.start>18000){recordings.delete(id);continue}
     req.voice.push([id,r.cid,Math.floor(performance.now()-r.start),r.done?.byteLength||0]);
     if(r.done&&last?.mic===id&&last.take===r.cid&&last.offset<r.done.byteLength){
       req.clip=r.cid;req.offset=last.offset;req.data=btoa(String.fromCharCode(...new Uint8Array(r.done.buffer).subarray(req.offset,req.offset+2048)))
     }
   }
   try{
     const r=await post(req);if(!running||identity!==session)break;
     lost=0;last=r;paused=r.pause;
     for(const [id,clip] of recordings)if(r.discard?.includes(clip.cid))recordings.delete(id);
     if(paused)recordings.clear();
     for(const id of active.keys())if(!r.use.includes(id)||!local.some(dev=>dev.id===id))stopDevice(id);
     for(const d of local)if(r.use.includes(d.id)&&!active.has(d.id)){
       try{await activate(d);browserNote=''}catch(e){browserNote='Нет доступа к '+d.label;localNote(browserNote)}
     }
     if(r.pcm)play(r.pcm);
   }catch(e){last=null;if(++lost>3){for(const id of active.keys())stopDevice(id);localNote('Нет связи с платой. Запись остановлена.')}}
   await new Promise(resolve=>setTimeout(resolve,last?.take?12:last?.pcm?38:active.size?95:450))
 }
}
async function share(mic){
 try{
   if(!isSecureContext||!navigator.mediaDevices)throw Error('Разрешения доступны на доверенной HTTPS-странице платы.');
   if(!context){
     context=new AudioContext();
     const work='class Capture extends AudioWorkletProcessor{constructor(){super();this.sum=0;this.n=0;this.phase=0;this.out=new Float32Array(400);this.i=0}process(inputs){for(const x of inputs[0][0]||[]){this.sum+=x;this.n++;this.phase+=8000;if(this.phase>=sampleRate){this.phase-=sampleRate;this.out[this.i++]=this.sum/this.n;this.n=this.sum=0;if(this.i===400){this.port.postMessage(this.out);this.i=0}}}return true}}registerProcessor("jarviceCapture",Capture)';
     const url=URL.createObjectURL(new Blob([work],{type:'application/javascript'}));
     await context.audioWorklet.addModule(url);URL.revokeObjectURL(url)
   }
   await context.resume();
   if(mic){
     const s=await navigator.mediaDevices.getUserMedia({audio:true});s.getTracks().forEach(t=>t.stop());permission=true
   }
   if(!running){
     identity=sessionStorage.jarviceNode||(sessionStorage.jarviceNode=hex(5));running=true;
     navigator.mediaDevices.addEventListener('devicechange',devices);
     await devices();pump(identity)
   }else await devices();
   $('leave').hidden=false;localNote('Устройство в сети. Отметьте нужные входы и выходы. Отключение останавливает запись.');
 }catch(e){localNote(e.message)}
}
function leave(){
 running=false;permission=false;identity='';for(const id of active.keys())stopDevice(id);
 navigator.mediaDevices?.removeEventListener('devicechange',devices);recordings.clear();local=[];
 if(context)context.close();context=null;$('leave').hidden=true;localNote('Устройство отключено.')
}
$('share').onclick=()=>share(false);$('record').onclick=()=>share(true);$('leave').onclick=leave;
window.addEventListener('pagehide',leave);
if(location.protocol!=='https:'||!isSecureContext){
 for(const id of ['share','record','nickname'])$(id).disabled=true;
 localNote('Для добавления звука браузера откройте HTTPS-сайт самой платы.')
}

async function poll(){if(!document.hidden){await send({op:'status'});await refresh()}setTimeout(poll,2200)}poll();
</script></body></html>)page";
