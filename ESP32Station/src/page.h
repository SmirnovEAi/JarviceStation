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
[hidden]{display:none!important}#blePin{font-size:22px;font-weight:650;letter-spacing:.03em;color:#116754;background:#eaf4ee;border-radius:12px;padding:12px}#bleTools .row{margin:12px 0}#bleNote{white-space:pre-wrap;overflow-wrap:anywhere}
#audioInvite{position:sticky;z-index:3;top:6px;background:#f5fff9;border:1px solid #116754;padding:16px;border-radius:14px}
#audioHosts .device{flex-wrap:wrap}#audioHosts button{font-size:14px}#vpnRegion{width:100%}#vpnNodes{padding:0;margin:8px 0 16px;list-style:none;max-height:246px;overflow:auto}
#vpnNodes li{display:flex;justify-content:space-between;gap:8px;padding:8px 4px;border-bottom:1px solid #e2ebe5;font-size:14px}
#vpnNodes strong{color:#116754}#vpnPick{margin:14px 0;padding:12px;background:#f3f8f5;border-radius:12px}
nav{margin-top:16px}nav a{padding:6px 10px;background:#dbe8df;border-radius:9px;text-decoration:none}
.identity{background:#f3f8f5;border-radius:14px;padding:16px}.identity strong{font-size:22px}
.state{font-weight:500;font-size:13px;color:#176958;margin-left:6px}
#keys{display:grid;grid-template-columns:1fr;align-items:start}#keys details{margin:0;padding:12px;min-width:0}
#keys summary,#how summary{font-size:16px}#keys label{display:block;margin-bottom:12px}
.provider{display:flex;gap:10px;align-items:center;flex-wrap:wrap;margin:12px 0;color:#425b52}
.provider select{flex:1;min-width:148px;margin:0;font-weight:550;color:#116754}
#keys>button{grid-column:1/-1}#keys details button{font-size:14px}
#log{font-size:14px;padding-left:22px}#log li{padding:5px 0}#authMessage{margin-bottom:0}
@media(min-width:680px){#keys{grid-template-columns:1fr 1fr}}

header{position:sticky;top:0;z-index:2;padding:12px 0;background:#eef3ed;gap:8px}
main{padding-top:0}#quick{display:flex;align-items:center;gap:9px;background:#fff;border-color:#d4e2d8;color:#142e27;border-radius:18px;font-size:14px}
#quick svg,#tiles svg,#micOpen svg{width:21px;height:21px;stroke:currentColor;stroke-width:1.9;fill:none;stroke-linecap:round;stroke-linejoin:round}
#quick,#grip{touch-action:pan-x}#quick svg[data-on="1"]{color:#0b7860}#quick svg[data-on="0"]{color:#80938c}
#quick:focus-visible,#tiles button:focus-visible{outline:3px solid #4da38e;outline-offset:3px}
#shade{padding:0;margin:0 auto;background:#eef3ed;color:inherit;inset:0 0 auto;border:0;width:min(820px,100%);max-width:100%;max-height:92vh;max-height:92dvh;overflow:auto;overscroll-behavior:contain;border-radius:0 0 24px 24px;box-shadow:0 16px 42px #001e1c29}
#shade[open]{animation:slideIn .22s ease-out}
@keyframes slideIn{from{transform:translateY(-65%);opacity:.4}}
@media(prefers-reduced-motion:reduce){#shade[open]{animation:none}}
#shade::backdrop{background:#0b251f70;backdrop-filter:blur(3px)}
html:has(#shade[open]){overflow:hidden}
#grip{position:sticky;top:0;background:#eef3ed;padding:14px 16px 10px;z-index:1}
#grip>.row{justify-content:space-between;margin-bottom:10px}#closeShade{border-radius:50%;height:36px;width:36px;padding:0;font-size:23px;color:#142e27;background:#fff;border-color:#d4e2d8}
#tiles{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px}
#tiles button{display:grid;gap:4px;text-align:left;min-width:0;background:white;color:#213e37;border:1px solid #d4e2d8;border-radius:16px;padding:13px;font-weight:600}
#tiles button[aria-pressed=true]{background:#116754;border-color:#116754;color:white}
#tiles span{font-weight:400;opacity:.88;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;min-width:0;font-size:13px}
#shade section{margin:0 16px 16px}#shadeError{color:#972c26}#shadeError:not(:empty){margin-top:8px}
#switchBT{margin:0 16px 10px}#switchBT button{flex:1;font-size:14px}
#micOpen{display:flex;align-items:center;gap:8px;border:0;text-align:left;padding:8px 0;background:transparent;color:#425b52;font-size:14px}
#level{flex:1;min-width:100px;height:20px;accent-color:#116754}#meterBox{background:#f3f8f5;padding:12px;margin:10px 0;border-radius:14px}#micOpen svg{flex-shrink:0}#micOpen[data-on="1"]{color:#0c725c}
@media(max-width:540px){h1{font-size:27px}#quick{gap:6px;padding:8px}#badge{font-size:13px}#grip{padding:9px}#shade section{padding:14px;margin:0 8px 12px}#tiles button{font-size:14px;padding:10px 8px}#tiles span{font-size:12px}#switchBT{margin:0 8px 9px}}
</style></head><body><main><header><h1>Джарвис</h1><button id="quick" aria-label="Открыть быстрые настройки Wi-Fi, VPN и Bluetooth" aria-controls="shade" aria-expanded="false"><span id="badge">ESP32-C3</span><svg aria-hidden="true" viewBox="0 0 24 24" id="wifiIcon"><path d="M2 8a16 16 0 0 1 20 0M5 12a11 11 0 0 1 14 0M8.5 16a6 6 0 0 1 7 0M12 20h.01"/></svg><svg aria-hidden="true" viewBox="0 0 24 24" id="vpnIcon"><path d="M12 2 3.5 6v5c0 5 3 8 8.5 11 5.5-3 8.5-6 8.5-11V6ZM8 12l3 3 5-6"/></svg><svg aria-hidden="true" viewBox="0 0 24 24" id="bleIcon"><path d="M6 6l12 12-6 4V2l6 4L6 18"/></svg><svg aria-hidden="true" viewBox="0 0 24 24" ><path d="M6 9l6 6 6-6"/></svg></button></header>
<div id="error" role="alert"></div>
<div id="audioInvite" hidden role="status"><strong>Запрошен выбор аудиовыхода</strong><small>Другая панель Джарвиса просит добавить звук этого устройства. Микрофон останется выключенным, если вы его не разрешали.</small>
<div class="row"><button id="acceptAudio">Выбрать выход здесь</button><button id="denyAudio" class="alt">Отклонить</button></div></div>
<section><h2>Команда</h2>
<label class="provider">Кто отвечает на ДжарвисGPT
<select id="provider" disabled><option value="alice">Алиса AI</option><option value="openai" selected>OpenAI</option></select></label>
<button id="micOpen" aria-label="Микрофоны и звук"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="9" y="2" width="6" height="13" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v4M9 22h6"/></svg><span id="voiceState" role="status">Проверяю микрофоны…</span></button>
<form id="ask"><textarea id="cmd" rows="2" maxlength="1600" placeholder="ДжарвисGPT, сколько дней в году?" required></textarea><button id="submit">Выполнить</button><button type="button" class="alt" data-op="stop">Стоп</button><button class="alt" type="button" id="test">Проверка связи</button></form>
<p id="result" role="status"></p><small>Джарвис · управление　 ДжарвисGPT · вопрос　 ДжарвисCode · ПК</small></section>
<nav class="row"><a href="#integrations">Интеграции</a><a href="#history">Журнал</a></nav>
<section id="integrations">
<h2>Интеграции</h2>
<div class="identity"><div class="row"><strong>ChatGPT</strong><span class="state" id="plan"></span></div>
<p id="accountHelp"></p><div class="row"><button id="signIn">Continue with ChatGPT</button>
<button class="alt" id="checkPlan">Проверить доступ</button><button class="alt" id="signOut">Выйти</button></div>
<details id="how"><summary>Вход через браузер</summary><p>Для нового входа запустите ChatGPT.command из папки ESP32Station на компьютере с браузером. В открытой вкладке нажмите Continue with ChatGPT. Для действующего входа этот шаг не нужен.</p>
<small>OpenAI возвращает браузер на 127.0.0.1. Одноразовый приёмник завершится после возврата. Плата сама получает и хранит токены. После входа нажмите «Проверить доступ».</small></details>
<p id="authMessage" role="status"></p></div>
<p id="services"></p><small>Раскройте нужный сервис. Пустые поля сохраняют прежние значения. Ключи не отображаются. Сохранённые настройки ещё не подтверждают доступ.</small>
<form id="keys" autocomplete="off"></form><p id="saved" role="status"></p>
<div class="row"><button id="musicCheck" class="alt">Проверить Яндекс Музыку</button><span id="musicState" class="state"></span></div><p id="musicNote"></p>
<details><summary>Вход по коду Яндекса</summary><p>Для приложения с правами Музыки сохраните Client ID и секрет, откройте Яндекс и введите выданный код.</p>
<button class="alt" id="yaStart">Открыть Яндекс</button>
<form id="yaForm" autocomplete="off"><label>Одноразовый код<input id="yaCode" type="password" maxlength="1024" required autocomplete="off"></label><button>Подключить</button></form></details></section>
<details id="history"><summary>Журнал станции</summary><small>Последние 24 события на ESP32. Без записи звука, текста запросов и ответов.</small>
<div class="row"><button id="reloadLog" class="alt">Обновить</button><button id="clearLog" class="alt">Очистить</button></div><ol id="log"></ol></details>
<dialog id="shade" aria-labelledby="shadeTitle">
<div id="grip"><div class="row"><h2 id="shadeTitle">Быстрые настройки</h2><button id="closeShade" aria-label="Закрыть настройки">×</button></div>
<div id="tiles"><button data-pane="wifi" aria-controls="wifi"><svg aria-hidden="true" viewBox="0 0 24 24" ><path d="M2 8a16 16 0 0 1 20 0M5 12a11 11 0 0 1 14 0M8.5 16a6 6 0 0 1 7 0M12 20h.01"/></svg>Wi-Fi<span id="wifiQuick">…</span></button><button data-pane="vpn" aria-controls="vpn"><svg aria-hidden="true" viewBox="0 0 24 24" ><path d="M12 2 3.5 6v5c0 5 3 8 8.5 11 5.5-3 8.5-6 8.5-11V6ZM8 12l3 3 5-6"/></svg>VPN<span id="vpnQuick">…</span></button><button data-pane="ble" aria-controls="ble"><svg aria-hidden="true" viewBox="0 0 24 24" ><path d="M6 6l12 12-6 4V2l6 4L6 18"/></svg>Bluetooth<span id="bleQuick">…</span></button></div><div id="shadeError" role="alert"></div></div>
<div class="row" id="switchBT" hidden><button data-pane="connections">Звук</button><button data-pane="ble">Связь с C3</button></div>
<section id="vpn" hidden>
<div class="row"><h2>VPN для OpenAI</h2><span id="vpnState" class="state"></span></div>
<p id="vpnSummary"></p>
<form id="vpnForm" autocomplete="off">
<label>Подписка HTTPS или ссылка на сервер<input type="password" id="vpnURL" maxlength="2048" spellcheck="false" placeholder="https://…    vless://…    wireguard://…" autocomplete="off"></label>
<button id="vpnLoad">Загрузить</button></form>
<label><small>Или выберите профиль .conf или список .txt до 4800 байт</small><input id="vpnFile" type="file" accept=".conf,.txt"></label>
<small>До 32 серверов WireGuard и VLESS через TCP + TLS. Поддерживаются списки ссылок и Base64. Для VLESS нужен UUID и проверяемый сертификат. REALITY, Vision, WebSocket и gRPC не поддерживаются. Ссылки и ключи зашифрованы на ESP32.</small>
<div id="vpnPick"><label>Страна сервера<select id="vpnRegion" disabled><option value="">Автоматически · все страны</option></select></label>
<small id="vpnHint">ESP32 выбирает сервер с наименьшей задержкой в выбранной стране.</small>
<ul id="vpnNodes" hidden></ul>
<button type="button" id="vpnPing" class="alt" disabled>Проверить пинг</button>
<button type="button" id="vpnCancel" class="alt" hidden>Остановить проверку</button></div>
<div id="vpnActions" class="row">
<button type="button" id="vpnStart" disabled>Подключить самый быстрый</button>
<button type="button" id="vpnRefresh" class="alt">Обновить</button>
<button type="button" id="vpnStop" class="alt">Отключить</button>
<button type="button" id="vpnForget" class="alt">Удалить</button></div>
<p id="vpnNote" role="status"></p>
<small>Только HTTPS-запросы платы к OpenAI. VLESS создаёт соединение на каждый запрос. При включённом VPN запросы без него блокируются. DNS, сайт, Алиса, музыка и звук остаются в обычной сети.</small>
</section>
<section id="wifi"><div class="row"><h2>Wi-Fi</h2><span id="usbState" class="state" role="status" hidden></span></div>
<small id="usbGuide" hidden>Настройка по кабелю работает без старой сети. Не отключайте USB до подтверждения нового подключения.</small>
<p id="network">Читаю настройки…</p>
<div class="row"><button data-op="scan" id="scan" class="alt">Найти сети</button><span>2,4 ГГц</span></div>
<label>Найденные сети<select id="list"><option>Можно ввести имя вручную</option></select></label>
<form id="wifiForm" autocomplete="off"><label>Имя сети (SSID)<input id="ssid" required maxlength="32" autocapitalize="none" spellcheck="false"></label>
<label>Пароль Wi-Fi<input id="password" type="password" maxlength="63" autocomplete="new-password"></label><button id="join">Подключить</button></form>
<div id="usbLinks" hidden><a href="https://jarvice.local/#connections">Открыть панель по Wi-Fi</a></div>
<small id="networkInfo" role="status">Если домашняя сеть недоступна, через 25 секунд появится Jarvice-C3.</small></section>
<section id="ble" hidden>
<div class="row"><h2>Bluetooth LE · связь с платой</h2><span class="state" id="bleState">Выключено</span></div>
<small>Настройка Wi-Fi и текстовые команды без роутера. Откройте сеанс через USB или HTTPS, затем выберите Jarvice-C3 и введите код в окне системы. Доступ для одного устройства на 5 минут. Оставьте вкладку открытой.</small>
<div class="row"><button id="bleStart">Открыть сеанс</button><button class="alt" id="bleConnect">Подключиться по Bluetooth</button><button class="alt" id="bleStop" disabled>Завершить</button></div>
<p id="blePin" hidden></p><small id="bleHelp"></small>
<div id="bleTools" hidden>
<form id="bleAsk"><label>Команда по Bluetooth<input id="bleText" maxlength="350" required placeholder="Джарвис, проверка связи"></label><button>Отправить</button></form>
<div class="row"><button id="bleTest" class="alt">Проверка связи</button><button id="bleCancel" class="alt">Стоп</button></div>
<h3>Wi-Fi платы через Bluetooth</h3>
<div class="row"><button id="bleScan" class="alt">Найти сети</button><label>Сети 2,4 ГГц<select id="bleNetworks"><option value="">Введите имя вручную</option></select></label></div>
<form id="bleWifi" autocomplete="off"><label>Имя сети<input id="bleSsid" maxlength="32" required autocapitalize="none" spellcheck="false"></label><label>Пароль<input type="password" id="blePass" autocomplete="new-password" maxlength="63"></label><button>Подключить Wi-Fi</button></form>
</div><p id="bleNote" role="status"></p></section>
<section id="connections" hidden><h2>Микрофоны и звук</h2>
<p id="lan"></p>
<h3>Bluetooth-аудио на телефоне или компьютере</h3><small id="localBluetooth"></small>
<div class="row"><button id="speakerPick">Выбрать колонку или наушники</button></div>
<div id="audioHosts"></div><p id="micStatus"></p>
<div class="row"><label>Название этого устройства<input id="nickname" maxlength="20" placeholder="Например, кухня"></label>
<button id="share" class="alt">Добавить динамики</button><button id="record">Разрешить микрофоны</button><button id="leave" class="alt" hidden>Отключить устройство</button></div>
<small id="localInfo">Разрешите звук на каждом телефоне или компьютере с этой страницы. Держите вкладку открытой. Для записи требуется разрешение браузера и защищённое соединение.</small>
<p id="bridgeNote"></p>
<h3>Микрофоны</h3><div id="inputs"></div>
<div id="meterBox"><div class="row"><button id="checkMic" class="alt">Проверить микрофон · 5 с</button><meter id="level" min="0" max="100" value="0" aria-label="Уровень сигнала"></meter></div>
<small id="meterNote" role="status">Проверяется микрофон этого браузера. Тест не сохраняет и не отправляет звук.</small>
<a href="#speechAccess" id="voiceLink">Настроить распознавание SpeechKit</a></div>
<small>При включении микрофона фразы с голосом отправляются через ESP32 в Яндекс SpeechKit, включая речь до проверки имени. Обращение должно быть первым словом. Выбирается самая ранняя фраза с подтверждённым именем.</small>
<h3>Воспроизведение</h3><div id="outputs"></div>
<small>Можно выбрать несколько выходов. На телефоне Bluetooth часто выбирается в самой системе.</small>
<h3>Сопряжённые устройства Mac</h3>
<form id="byname"><label>Название устройства<input id="btName" required maxlength="64" placeholder="Точное имя"></label><button>Подключить по имени</button></form>
<div id="paired"></div>
<small>Новые гарнитуры сначала сопрягите в настройках Bluetooth компьютера или телефона. После подключения выберите их входы и выходы выше. Отдельный передатчик WROOM поддерживает один выход.</small>
<div id="routeError" role="status"></div></section>
<section id="hardware" hidden><h2>Выход платы</h2><p id="audio"></p><div class="row"><button class="alt" id="tone">Проверить звук</button>
<button data-op="btScan" id="btScan">Найти Bluetooth-устройства</button><button data-op="btOff" class="alt" id="btOff">Отключить</button></div><div id="devices"></div>
<small>Микрофон INMP441 подключается отдельно. Удерживайте BOOT после запуска платы, говорите и отпустите для отправки в SpeechKit.</small></section>
</dialog></main>
<script>
const $=id=>document.getElementById(id);
const wired=document.documentElement.dataset.usb==='1';
function usbState(connected){
 if(!wired)return;
 $('usbState').textContent=connected?'USB · подключено':'USB · ожидаю плату';
 if(!connected){
   $('join').disabled=$('scan').disabled=true;
   $('badge').textContent='Нет связи по USB';
   $('usbLinks').hidden=true;
   $('voiceState').textContent='Нет связи с платой по USB';$('micOpen').dataset.on='0';
   $('network').textContent='Подключите ESP32-C3 кабелем передачи данных. Панель повторит попытку автоматически.';
   $('networkInfo').textContent='';
 }
}
if(wired){
 $('usbGuide').hidden=$('usbState').hidden=false;
 usbState(false)
}
const shade=$('shade'),modes=['wifi','vpn','ble','connections'];
let pane='wifi',lastVoice=null,voiceNodes=[];
function openPane(next,change=true){
 if(!modes.includes(next))return;
 if(next!=='connections')endTest();
 pane=next;
 const sound=next==='connections',bt=sound||next==='ble';
 for(const id of modes)$(id).hidden=next!==id;
 $('hardware').hidden=!sound;$('switchBT').hidden=!bt;
 for(const b of document.querySelectorAll('[data-pane]')){
   const selected=b.dataset.pane===next||(b.parentNode.id==='tiles'&&bt&&b.dataset.pane==='ble');
   b.setAttribute('aria-pressed',String(selected));b.classList.toggle('alt',!selected)
 }
 if(change&&location.hash!=='#'+next)history.replaceState(null,'',location.pathname+'#'+next);
 if(!shade.open)shade.showModal();
 $('quick').setAttribute('aria-expanded','true');shade.scrollTop=0;
 if(sound&&lastVoice)refresh()
}
function followHash(){
 const key=location.hash.slice(1);
 if(modes.includes(key))openPane(key,false);
 else if(shade.open)shade.close()
}
$('quick').onclick=()=>openPane(pane);
$('micOpen').onclick=()=>openPane('connections');
for(const b of document.querySelectorAll('[data-pane]'))b.onclick=()=>openPane(b.dataset.pane);
$('closeShade').onclick=()=>shade.close();
shade.onclick=e=>{if(e.target===shade&&e.clientY>shade.getBoundingClientRect().bottom)shade.close()};
shade.onclose=()=>{
 $('quick').setAttribute('aria-expanded','false');
 if(modes.includes(location.hash.slice(1)))history.replaceState(null,'',location.pathname)
};
window.addEventListener('hashchange',followHash);
for(const id of ['quick','grip']){
 const target=$(id);let y=null;
 target.addEventListener('pointerdown',e=>{y=e.clientY});
 target.addEventListener('pointercancel',()=>{y=null});
 target.addEventListener('pointerup',e=>{
   if(y===null)return;const delta=e.clientY-y;y=null;
   if(id==='quick'&&delta>35)openPane(pane);
   if(id==='grip'&&delta< -35)shade.close()
 })
}
function refreshVoice(){
 if(!lastVoice)return;
 const nodes=voiceNodes.filter(n=>n.dev.some(a=>a[2]==='i'&&a[3]));
 const count=nodes.length,denied=[401,403].includes(lastVoice.sttCode);
 const configured=lastVoice.services.includes(lastVoice.sttSource==='alice'?'ALICE_API_KEY':'speech');
 const ready=count&&lastVoice.ip&&lastVoice.clockOK&&configured&&!denied;
 const active=nodes.some(n=>n.hearing),bad=nodes.find(n=>n.inputError);
 const msg=!lastVoice.ip?'Для распознавания подключите ESP32 к Wi-Fi':!lastVoice.clockOK?'Жду синхронизации времени на ESP32':
   !configured?'Добавьте ключ SpeechKit':denied?'SpeechKit отклонил доступ ('+lastVoice.sttCode+'). Проверьте ключ в «Интеграциях»':bad?'Нет сигнала с микрофона. Проверьте доступ в системе':
   !count?'Выберите микрофон для голосовых команд':active?'Слышу речь…':
   nodes.some(n=>n.listening)?'Микрофон работает · скажите «Джарвис»':'Микрофон выбран · ожидаю звук';
 $('micOpen').dataset.on=ready&&!bad?'1':'0';$('voiceState').textContent=msg;
 $('micStatus').textContent=msg
}
function quickStatus(d){
 lastVoice=d;
 $('wifiQuick').textContent=d.connecting?'Подключение':d.wifi||'Нет сети';
 $('vpnQuick').textContent=d.vpnState==='up'?'Подключён':d.vpnState==='off'?'Выключен':'Нет связи';
 $('bleQuick').textContent=$('bleState').textContent;
 for(const [id,on] of [['wifi',d.ip],['vpn',d.vpnState==='up'],['ble',d.bleState==='linked']])$(id+'Icon').dataset.on=on?'1':'0';
 refreshVoice()
}
new MutationObserver(()=>{$('shadeError').textContent=$('error').textContent}).observe($('error'),{childList:true});
const fields={ALICE_FOLDER_ID:'Алиса AI · ID каталога',ALICE_API_KEY:'Алиса AI · API-ключ',SPOTIFY_CLIENT_ID:'Spotify · Client ID',SPOTIFY_REFRESH_TOKEN:'Spotify · Refresh token',YANDEX_CLIENT_ID:'Яндекс · Client ID',YANDEX_CLIENT_SECRET:'Яндекс · Client Secret',PC_WOL_MAC_ADDR:'ПК · MAC-адрес',speech:'Яндекс SpeechKit · API-ключ',music:'Яндекс Музыка · OAuth',OPENAI_API_KEY:'OpenAI · API-ключ',OPENAI_MODEL:'OpenAI · модель',SMARTBOARD_YANDEX_HOME_TOKEN:'Яндекс Дом · токен',YANDEX_TV_ID:'Яндекс ТВ · ID',HA_URL:'Home Assistant · HTTPS',HA_TOKEN:'Home Assistant · токен',SBER_TV_ENTITY:'Сбер ТВ · сущность',PC_URL:'ПК · HTTPS',PC_KEY:'ПК · ключ',SPOTIFY_ACCESS_TOKEN:'Spotify · токен',YOUTUBE_API_KEY:'YouTube · ключ',ANTHROPIC_API_KEY:'Claude · ключ',ANTHROPIC_MODEL:'Claude · модель'};
const groups=[
 ['Алиса AI',['ALICE_FOLDER_ID','ALICE_API_KEY'],'Укажите ID каталога Яндекс Облака и ключ для генерации текста. После сохранения выберите Алису AI над командой. Озвучку выполняет SpeechKit. Запросы могут быть платными.'],
 ['OpenAI API',['OPENAI_API_KEY','OPENAI_MODEL'],'При выборе OpenAI приоритет у входа ChatGPT. Оставьте модель пустой для автовыбора по плану.'],
 ['Яндекс Музыка',['music','YANDEX_CLIENT_ID','YANDEX_CLIENT_SECRET'],'Джарвис, включи песню Кино Группа крови'],
 ['Яндекс SpeechKit',['speech'],'Введите секрет API-ключа сервисного аккаунта. Для распознавания нужны роль ai.speechkit-stt.user и область yc.ai.speechkitStt.execute. Запросы могут быть платными.'],
 ['Яндекс Дом',['SMARTBOARD_YANDEX_HOME_TOKEN'],'Джарвис, проверь умный дом'],
 ['Яндекс ТВ',['YANDEX_TV_ID'],'Нужен также токен Яндекс Дома. Джарвис, Яндекс ТВ громче'],
 ['Сбер ТВ · Home Assistant',['HA_URL','HA_TOKEN','SBER_TV_ENTITY'],'Джарвис, Сбер ТВ тише'],
 ['Spotify Connect',['SPOTIFY_CLIENT_ID','SPOTIFY_REFRESH_TOKEN','SPOTIFY_ACCESS_TOKEN'],'Джарвис, включи Spotify Queen. Используйте пару PKCE или токен доступа.'],
 ['YouTube Music',['YOUTUBE_API_KEY'],'Без ключа выдаётся ссылка на поиск.'],
 ['Claude',['ANTHROPIC_API_KEY','ANTHROPIC_MODEL'],'Джарвис, спроси Клода'],
 ['Удалённый ПК · Codex',['PC_URL','PC_KEY'],'ДжарвисCode · агент на вашем ПК принимает подписанные задания.'],
 ['Wake-on-LAN',['PC_WOL_MAC_ADDR'],'Джарвис, включи ПК. MAC в формате 00:11:22:33:44:55.']
];
const cards=[];
for(const [title,names,hint] of groups){
 const card=document.createElement('details'),head=document.createElement('summary'),badge=document.createElement('span');
 badge.className='state';head.textContent=title+' ';head.append(badge);card.append(head);
 const desc=document.createElement('small');desc.textContent=hint;card.append(desc);
 for(const name of names){
   const label=document.createElement('label'),input=document.createElement('input');input.name=name;input.autocomplete='off';
   input.type=/MODEL|URL|ENTITY|_ID|ADDR/.test(name)?'text':'password';
   input.maxLength=2048;label.textContent=fields[name];label.append(input);card.append(label);
 }
 if(names.includes('speech')){
   card.id='speechAccess';
   const st=document.createElement('p');st.id='speechStatus';st.setAttribute('role','status');card.append(st);
   const info=document.createElement('small');info.textContent='Проверка отправит полсекунды тишины. При успехе плата запомнит выбор для распознавания. Озвучка использует ключ SpeechKit.';card.append(info);
   const row=document.createElement('div');row.className='row';
   for(const source of ['speech','alice']){
     const b=document.createElement('button');b.type='button';b.className='alt';b.id=source+'Probe';
     b.textContent=source==='alice'?'Проверить и выбрать ключ Алисы':'Проверить и выбрать ключ SpeechKit';
     b.onclick=async()=>{
       if($('keys').elements[source==='alice'?'ALICE_API_KEY':'speech'].value.trim()){st.textContent='Сначала сохраните введённый ключ.';return}
       speechPending=true;
       if(!await send({op:'checkSpeech',source})){speechPending=false;st.textContent=$('error').textContent}
     };
     row.append(b)
   }
   card.append(row)
 }
 const del=document.createElement('button');del.type='button';del.className='alt';del.textContent='Сбросить настройки сервиса';
 del.onclick=async()=>{if(confirm('Удалить настройки «'+title+'» с ESP32?')){if(await send({op:'keys',values:Object.fromEntries(names.map(n=>[n,null]))})){for(const n of names)$('keys').elements[n].value='';$('saved').textContent='Настройки удалены.'}}};
 card.append(del);$('keys').append(card);cards.push({names,badge,del});
}
let meterTest=null;
function endTest(note){
 const test=meterTest;meterTest=null;
 if(!test)return;
 clearTimeout(test.timer);clearInterval(test.watch);
 test.stream?.getTracks().forEach(t=>t.stop());
 test.ctx?.close().catch(()=>{});
 $('checkMic').textContent='Проверить микрофон · 5 с';$('level').value=0;
 $('meterNote').textContent=note||'Проверка завершена.'
}
async function checkLocalMic(){
 if(meterTest){endTest();return}
 const test=meterTest={peak:0};
 $('checkMic').textContent='Остановить проверку';
 try{
   if(!window.isSecureContext||!navigator.mediaDevices?.getUserMedia)throw Error('secure');
   $('meterNote').textContent='Подтвердите доступ к микрофону этого устройства.';
   const ctx=test.ctx=new AudioContext();
   await ctx.resume();
   if(test!==meterTest)return;
   const stream=await navigator.mediaDevices.getUserMedia({audio:true});
   if(test!==meterTest){stream.getTracks().forEach(t=>t.stop());return}
   test.stream=stream;
   const src=test.src=ctx.createMediaStreamSource(stream),an=ctx.createAnalyser();
   an.fftSize=1024;src.connect(an);
   const data=new Float32Array(an.fftSize);
   $('meterNote').textContent='Скажите несколько слов. '+(stream.getAudioTracks()[0]?.label||'');
   test.watch=setInterval(()=>{
     an.getFloatTimeDomainData(data);
     let sum=0;for(const x of data)sum+=x*x;
     const rms=Math.sqrt(sum/data.length);
     test.peak=Math.max(test.peak,rms);
     $('level').value=Math.min(100,Math.round(1000*rms))
   },65);
   test.timer=setTimeout(()=>endTest(test.peak>.005?'Сигнал есть. Для команд выберите вход и проверьте доступ SpeechKit.':'Сигнал слабый или отсутствует. Проверьте выбранный вход и громкость микрофона.'),5000)
 }catch(e){if(test===meterTest)endTest(e.message==='secure'?'Откройте доверенную HTTPS-страницу или USB-панель на 127.0.0.1.':'Не удалось включить микрофон. Проверьте разрешения системы и браузера.')}
}
$('checkMic').onclick=checkLocalMic;
shade.addEventListener('close',()=>endTest());
window.addEventListener('pagehide',()=>endTest());
document.addEventListener('visibilitychange',()=>{if(document.hidden)endTest()});
$('voiceLink').onclick=()=>{
 shade.close();$('speechAccess').open=true;
 setTimeout(()=>$('speechAccess').scrollIntoView(),0)
};
let speechPending=false,speechResult='';
let chosen='openai',switching=false,waitingUntil=0,musicPending=false,loginPending=false,readyLogin=location.hash==='#signin';
const accountPage=location.hash.startsWith('#return=');
function showAccount(d){
 const present=d.chatgpt==='saved';
 $('speechProbe').disabled=d.busy||!d.ip||!d.services.includes('speech');
 $('aliceProbe').disabled=d.busy||!d.ip||!d.services.includes('ALICE_API_KEY');
 const source=d.sttSource==='alice'?'Алиса AI':'SpeechKit';
 if(speechPending){
   $('speechStatus').textContent=d.result||'';if(!d.busy){speechPending=false;speechResult=d.result||''}
 }else $('speechStatus').textContent=speechResult||'Ключ для распознавания · '+source+' · '+(d.sttCode===200?'Доступ подтверждён':d.sttCode>0?'HTTP '+d.sttCode:'Доступ не проверен');
 $('musicState').textContent=d.musicCheck===1?'Доступ проверен':d.musicCheck===-1?'Проверка не прошла':d.services.includes('music')?'Вход сохранён':'Нет входа';
 $('musicCheck').disabled=d.busy||!d.services.includes('music');
 if(musicPending){$('musicNote').textContent=d.result||'';if(!d.busy)musicPending=false}
 $('plan').textContent=present?(d.planCheck===1?'Доступ проверен':d.planCheck===-1?'Вход сохранён · проверка не прошла':'Вход сохранён'):d.chatgpt==='legacy'?'Нужен перенос':d.chatgpt==='error'?'Ошибка чтения':'Нет входа';
 if(!switching) {
   chosen=d.provider||'openai';$('provider').value=chosen;$('provider').disabled=d.busy;
 }
 $('accountHelp').textContent=present?(d.provider==='alice'?'Сейчас отвечает Алиса AI. Вход ChatGPT сохранён для переключения на OpenAI.':'ДжарвисGPT использует план ChatGPT. Для проверки запрашивается список моделей.'):
 d.chatgpt==='legacy'?'Найдена запись прежней панели. Перенесите её один раз по USB или войдите заново.':'Войдите для использования плана или настройте отдельный API-ключ и модель.';
 $('checkPlan').disabled=$('signOut').disabled=!present||d.busy;
 $('signIn').disabled=d.busy;
 if(loginPending){$('authMessage').textContent=d.result||'';if(!d.busy)loginPending=false}
 $('services').textContent='Настройки на ESP32';
 for(const {names,badge,del} of cards){
   const count=names.filter(n=>d.services.includes(n)).length;
   badge.textContent=count?'Сохранено · '+count:'Настроить';del.hidden=!count;
   for(const name of names)$('keys').elements[name].placeholder=d.services.includes(name)?'Сохранено на плате':'';
 }
}
async function accountAction(data){
 loginPending=true;if(!await send(data)){loginPending=false;$('authMessage').textContent=$('error').textContent}
}
$('signIn').onclick=async()=>{
 if(!readyLogin){$('how').open=true;$('authMessage').textContent='Запустите одноразовый приёмник на компьютере с браузером.';return}
 try{const r=await post({op:'authStart'});if(new URL(r.url).origin==='https://auth.openai.com')location.assign(r.url)}
 catch(e){$('authMessage').textContent=e.message}
};
$('musicCheck').onclick=async()=>{musicPending=true;if(!await send({op:'musicCheck'}))musicPending=false};
$('checkPlan').onclick=()=>accountAction({op:'authCheck'});
$('signOut').onclick=()=>{if(confirm('Отозвать доступ ChatGPT и выйти на ESP32?'))accountAction({op:'authExit'})};
$('yaStart').onclick=async()=>{try{const d=await post({op:'yandexStart'});if(new URL(d.url).origin==='https://oauth.yandex.ru')window.open(d.url,'_blank','noopener,noreferrer')}catch(e){$('saved').textContent=e.message}};
$('yaForm').onsubmit=async e=>{e.preventDefault();const code=$('yaCode').value.trim();e.target.reset();await accountAction({op:'yandexCode',code})};
async function showLog(){
 try{
   const d=await post({op:'events'});$('log').replaceChildren();
   for(const [epoch,what,phase] of d.events){
     const li=document.createElement('li');li.textContent=(epoch>1700000000?new Date(epoch*1000).toLocaleString('ru-RU'):'До синхронизации')+' · '+what+' · '+['Принято','Готово','Ошибка'][phase];$('log').append(li)
   }
   if(!d.events.length)$('log').textContent='Журнал пуст.'
 }catch(e){$('log').textContent=e.message}
}
$('reloadLog').onclick=showLog;
$('history').ontoggle=()=>{if($('history').open)showLog()};
$('clearLog').onclick=async()=>{if(confirm('Очистить журнал на ESP32?')&&await send({op:'clearEvents'}))showLog()};
async function signInReturn(){
 if(!readyLogin&&!accountPage)return;
 const params=new URLSearchParams(location.hash.slice(8));
 window.history.replaceState(null,'',location.pathname+'#integrations');$('integrations').scrollIntoView();
 if(!accountPage)return;
 if(['code','state','client_id','error'].some(k=>params.getAll(k).length>1))return;
 await accountAction({op:'authFinish',code:params.get('code')||'',state:params.get('state')||'',client:params.get('client_id')||'',error:params.has('error')})
}
const save=document.createElement('button');save.textContent='Сохранить';$('keys').append(save);
let networks='',peers='';
let vpnSet='',vpnRegion='',nodeView='',vpnPending=false;
const displayCountries=typeof Intl.DisplayNames==='function'?new Intl.DisplayNames(['ru'],{type:'region'}):null;
function countryName(code){
 if(code==='XX')return 'Страна не указана';
 if(!/^[A-Z]{2}$/.test(code))return 'Неизвестно';
 return displayCountries?.of(code)||code;
}
function vpnStatus(d){
 lastVpn=d;
 const on=d.vpnState!=='off',locked=d.busy||location.protocol!=='https:';
 const protocols=d.vpnKinds||'';
 const kind=i=>protocols[i]==='V'?'VLESS':'WireGuard';
 $('vpnState').textContent=d.vpnState==='up'?(protocols[d.vpnActive]==='V'?'VLESS · сервер проверен':'WireGuard подключён'):on?'Прямые запросы заблокированы':'Выключен';
 const codes=d.vpnCountries||'',select=$('vpnRegion');
 const rows=(codes.match(/../g)||[]).map((code,i)=>({i,code,kind:kind(i),ms:(d.vpnPing||[])[i]||0}));
 const changed=vpnSet!==codes||vpnRegion!==d.vpnRegion;
 if(changed){
   vpnSet=codes;vpnRegion=d.vpnRegion;
   select.replaceChildren(new Option('Автоматически · все страны',''));
   for(const code of [...new Set(rows.map(x=>x.code))].sort((a,b)=>countryName(a).localeCompare(countryName(b),'ru'))){
     select.add(new Option(countryName(code)+' · '+rows.filter(x=>x.code===code).length,code))
   }
   select.value=vpnRegion||'';
 }
 const visible=rows.filter(x=>!select.value||x.code===select.value);
 const signature=JSON.stringify([visible,d.vpnActive]);
 if(signature!==nodeView){
   nodeView=signature;
   $('vpnNodes').replaceChildren();
   for(const n of visible.sort((a,b)=>(a.ms>0?a.ms:65535)-(b.ms>0?b.ms:65535)||a.i-b.i)){
     const li=document.createElement('li'),label=document.createElement(n.i===d.vpnActive?'strong':'span'),ms=document.createElement('span');
     label.textContent=countryName(n.code)+' · '+n.kind+' · №'+(n.i+1)+(n.i===d.vpnActive?(n.kind==='VLESS'?' · выбран':' · подключён'):'');
     ms.textContent=n.ms>0?n.ms+' мс':n.ms<0?'Нет ответа':'—';
     li.append(label,ms);$('vpnNodes').append(li)
   }
   $('vpnNodes').hidden=!visible.length;
 }
 if(!d.busy)vpnPending=false;
 $('vpnCancel').hidden=!vpnPending||!d.busy;
 select.disabled=locked||!rows.length;
 $('vpnPing').disabled=locked||!rows.length;
 const active=d.vpnActive>=0?rows[d.vpnActive]:null;
 const preview=on&&select.value!==vpnRegion;
 $('vpnHint').textContent=preview?
   (active?'Подключён сервер №'+(active.i+1)+' · '+countryName(active.code)+'. ':'')+'Для смены страны нажмите «Подключить самый быстрый». Пинг не переключает VPN.':
   rows.length?'ESP32 повторит пинг и проверит соединение. Для VLESS проверяются оба сертификата TLS. Узлы без ответа на пинг проверяются последними.':'Сначала загрузите список. Плата выберет самый быстрый сервер среди доступных стран.';
 $('vpnSummary').textContent=d.vpnProfileSaved?'Серверов VPN на плате — '+rows.length+'.':d.vpnSource?'Ссылка сохранена. Профиль ещё не загружен.':'Добавьте ссылку и загрузите профиль.';
 $('vpnNote').textContent=location.protocol!=='https:'?'Для настройки нужен HTTPS.':vpnPending&&d.busy?d.result:d.vpnNote||'';
 $('vpnFile').disabled=$('vpnLoad').disabled=$('vpnURL').disabled=on||locked;
 $('vpnRefresh').disabled=locked||on||!d.vpnSource;
 $('vpnStart').disabled=locked||!d.vpnProfileSaved;
 $('vpnStart').textContent=on&&!preview?'Перевыбрать самый быстрый':'Подключить самый быстрый';
 $('vpnStop').disabled=locked||!on;
 $('vpnForget').disabled=locked||(!d.vpnProfileSaved&&!d.vpnSource);
}
let lastVpn;
$('vpnRegion').onchange=()=>{if(lastVpn)vpnStatus(lastVpn)};
$('vpnPing').onclick=()=>vpnDo('ping');
$('vpnCancel').onclick=()=>send({op:'stop'});
async function vpnDo(action,source){
 const country=$('vpnRegion').value;
 vpnPending=action==='ping'||action==='connect';
 if(action==='import'||action==='connect')waitingUntil=Date.now()+25000;
 if(await send({op:'vpn',action,source,country})){
   if(source||action==='forget')$('vpnURL').value='';
   $('vpnNote').textContent='Проверяю настройки…'
 }else{
   vpnPending=false;$('vpnNote').textContent=$('error').textContent;
 }
}
$('vpnForm').onsubmit=e=>{e.preventDefault();const v=$('vpnURL').value.trim();if(v)vpnDo('import',v);else $('vpnNote').textContent='Вставьте ссылку в поле.'};
$('vpnFile').onchange=async e=>{
 const f=e.target.files[0];e.target.value='';
 if(!f)return;
 if(f.size>4800||!f.size){$('vpnNote').textContent='Ожидается файл до 4800 байт.';return}
 try{
   const raw=await f.text();
   if(/^https?:/i.test(raw.trim()))throw Error();
   await vpnDo('import',raw)
 }catch{$('vpnNote').textContent='Не удалось прочитать файл VPN.'}
};
$('vpnRefresh').onclick=()=>vpnDo('import');
$('vpnStart').onclick=()=>vpnDo('connect');
$('vpnStop').onclick=()=>vpnDo('off');
$('vpnForget').onclick=()=>{if(confirm('Отключить VPN и удалить ссылку и профиль с ESP32?'))vpnDo('forget')};
function render(d){
 showBLE(d);quickStatus(d);
 usbState(true);$('usbLinks').hidden=!wired||!d.ip;
 vpnStatus(d);
 $('lan').textContent=d.ip?'Сайт ESP32 в Wi-Fi · ':'Подключите станцию к Wi-Fi.';
 if(d.ip){
   const link=document.createElement('a');link.href='https://jarvice.local/';link.textContent=link.href;$('lan').append(link)
 }
 $('badge').textContent=(wired?'USB · ':'ESP32-C3 · ')+(d.wifi?'в сети':'без Wi-Fi');
 $('network').textContent=d.wifi?d.wifi+' · '+d.ip:'Подключите плату к домашней сети';
 $('networkInfo').textContent=d.scanning?'Ищу сети 2,4 ГГц…':d.connecting?'Подключаюсь к новой сети…':d.wifiNote || (wired?'Выберите найденную сеть или введите имя вручную.':'Если домашняя сеть недоступна, через 25 секунд появится Jarvice-C3.');
 $('join').disabled=$('scan').disabled=d.connecting||d.scanning||d.busy;
 if(d.busy)waitingUntil=Date.now()+55000;else waitingUntil=0;
 $('result').textContent=d.result||'';
 if(/^https:\/\/(music\.youtube\.com|open\.spotify\.com)\//.test(d.result||'')){
   const a=document.createElement('a');a.href=d.result;a.target='_blank';a.rel='noopener noreferrer';a.textContent=d.result;$('result').replaceChildren(a)
 }$('submit').disabled=d.busy||switching;
 $('audio').textContent=d.bt?d.bt:'Для звука с C3 на колонку напрямую нужен передатчик A2DP. Звук через Mac или телефон настраивается выше.';
 $('btScan').disabled=$('btOff').disabled=!d.bt;
 showAccount(d);
 const names=JSON.stringify(d.networks);
 if(networks!==names){networks=names;$('list').replaceChildren(new Option('Выбрать сеть',''),...d.networks.map(n=>new Option(n,n)))}
 const rows=JSON.stringify(d.devices);
 if(rows!==peers){peers=rows;$('devices').replaceChildren();for(const item of d.devices){const b=document.createElement('button');b.textContent='Подключить '+item.name+' · '+item.id;b.onclick=()=>send({op:'btPair',id:item.id});$('devices').append(b)}}
}
async function send(body){
 try{const r=await fetch('/station',{method:'POST',headers:{'Content-Type':'application/json','X-SmartBoard':'1'},body:JSON.stringify(body),signal:typeof AbortSignal.timeout==='function'?AbortSignal.timeout(20000):undefined});
 const d=await r.json();
 if(r.ok&&!d.ok){$('error').textContent=d.message||'Проверьте параметры.';return false}
 if(!r.ok)throw Error(d.message||'Ошибка запроса');
 $('error').textContent='';render(d);return true
 }catch(e){if(wired)usbState(false);if(blePipe&&body.op==='status')return false;if(!wired&&body.op==='status'&&Date.now()<waitingUntil)return false;$('error').textContent='Не удалось обновить панель. '+e.message;return false}
}
$('list').onchange=()=>{$('ssid').value=$('list').value};
$('wifiForm').onsubmit=async e=>{e.preventDefault();if(await send({op:'wifi',ssid:$('ssid').value,password:$('password').value}))$('password').value=''};
$('keys').onsubmit=async e=>{e.preventDefault();const values=Object.fromEntries([...new FormData(e.target)].filter(([,v])=>v.trim()));if(await send({op:'keys',values})){e.target.reset();speechResult='';$('saved').textContent='Сохранено на плате.'}};
$('provider').onchange=async e=>{
 const provider=e.target.value;
 switching=true;$('provider').disabled=$('submit').disabled=true;
 try{if(await send({op:'provider',provider}))chosen=provider}
 finally{switching=false;$('provider').value=chosen;$('provider').disabled=$('submit').disabled=false}
};
const run=text=>!switching&&send({op:'run',text,provider:chosen});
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
 voiceNodes=d.nodes;refreshVoice();
 if(d.winner)$('micStatus').textContent+=' · Последний ответивший микрофон · '+d.winner;
 const key=JSON.stringify(d.nodes,(k,v)=>['frames','played','hearing','listening'].includes(k)?undefined:v)+peers;if(graph===key)return;graph=key;endpoints=[];
 webHosts(d.nodes);
 $('bridgeNote').textContent=d.nodes.map(n=>n.note?n.name+' · '+n.note:'').filter(Boolean).join(' · ');
 for(const name of ['inputs','outputs','paired'])$(name).replaceChildren();
 for(const n of d.nodes)for(const [id,label,type,active] of n.dev){
   const ep={node:n.id,id,label,type,active};endpoints.push(ep);
   const row=document.createElement('label');row.className='device';
   const title=document.createElement('span');title.textContent=label+' · '+n.name+(n.usb?' · USB':'');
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
async function refresh(){try{renderPeers(await post(peersQuery()))}catch(e){msg(e.message)}}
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
const canShare=!wired&&location.protocol==='https:'&&isSecureContext;
const speakerPicker=canShare&&!!navigator.mediaDevices?.selectAudioOutput&&'setSinkId' in HTMLMediaElement.prototype;
let visibleHere=canShare,approvedSink=null,workletReady=false,deviceVersion=0;
const browserId=canShare?sessionStorage.jarviceNode||(sessionStorage.jarviceNode=hex(5)):'';
const browserName=()=>$('nickname').value.trim().slice(0,20)||'Браузер '+browserId.slice(-4);
$('nickname').placeholder=browserId?browserName():'Название устройства';
function peersQuery(){
 const d={op:'peers'};
 if(visibleHere&&!running)Object.assign(d,{visit:true,id:browserId,name:browserName()});
 return d
}
async function askAudio(node,dismiss=false){
 try{
   await post({op:'inviteAudio',node,dismiss});
   if(dismiss)$('audioInvite').hidden=true;
   else msg('Запрос показан на выбранном устройстве. Подтвердите выбор на его экране.');
   graph='';await refresh()
 }catch(e){msg(e.message)}
}
function webHosts(nodes){
 const list=$('audioHosts');list.replaceChildren();
 const own=nodes.find(n=>n.id===browserId&&n.browser);
 $('audioInvite').hidden=!own?.invited;
 for(const n of nodes.filter(n=>n.browser)){
   const row=document.createElement('div');row.className='device';
   const label=document.createElement('span');
   const self=n.id===browserId;
   label.textContent=n.name+(self?' · здесь':'')+' · '+(n.dev.length?'устройств звука: '+n.dev.length:'звук не разрешён');
   const b=document.createElement('button');b.className='alt';b.type='button';
   b.textContent=self?'Выбрать выход':n.invited?'Ожидаю выбора':'Запросить выбор';
   b.disabled=self?!canShare:!!n.invited;
   b.onclick=()=>self?chooseSpeaker():askAudio(n.id);
   row.append(label,b);list.append(row)
 }
 if(!list.children.length)list.textContent='Откройте сайт платы по HTTPS на телефоне или компьютере.'
}
async function chooseSpeaker(){
 if(!canShare)return;
 try{
   if(speakerPicker){
     const sink=await navigator.mediaDevices.selectAudioOutput();
     if(!sink?.deviceId)return;
     approvedSink=sink
   }
   if(await share(false)){
     if(!speakerPicker)localNote('Выберите выход ниже. Если доступен только системный выход, переключите Bluetooth в настройках телефона или компьютера.');
     else localNote('Добавлен выход «'+(approvedSink.label||'Аудиоустройство')+'». Отметьте его в разделе «Воспроизведение».');
     if(!$('audioInvite').hidden)await askAudio(browserId,true)
   }
 }catch(e){localNote(e.name==='NotAllowedError'?'Выбор отменён или запрещён браузером. Можно использовать системный выход.':'Не удалось выбрать выход. Проверьте сопряжение в системе.')}
}
$('speakerPick').onclick=chooseSpeaker;
$('acceptAudio').onclick=chooseSpeaker;
$('denyAudio').onclick=()=>askAudio(browserId,true);
$('speakerPick').textContent=speakerPicker?'Выбрать колонку или наушники':'Показать доступные выходы';
$('localBluetooth').textContent=canShare?'Сначала подключите гарнитуру в настройках Bluetooth этого устройства. Выбор на других экранах подтверждается их владельцем.':'Откройте HTTPS-сайт платы по Wi-Fi на каждом устройстве, через которое нужен звук.';
$('speakerPick').disabled=!canShare;
async function devices(event){
 if(!running)return;
 const version=++deviceVersion;
 const rows=await navigator.mediaDevices.enumerateDevices(),next=[];
 if(approvedSink&&!rows.some(d=>d.kind==='audiooutput'&&d.deviceId===approvedSink.deviceId)){
   if(event?.type==='devicechange')approvedSink=null;
   else rows.push(approvedSink)
 }
 if(approvedSink)rows.sort((a,b)=>Number(b.deviceId===approvedSink.deviceId)-Number(a.deviceId===approvedSink.deviceId));
 const sinks=rows.filter(r=>r.kind==='audiooutput'&&r.deviceId&&r.deviceId!=='default'&&r.deviceId!=='communications');
 next.push({id:'ffff00',type:'o',label:'Системный выход',raw:''});
 for(const r of rows){
   const input=r.kind==='audioinput';if(!input&&r.kind!=='audiooutput')continue;
   if(input?(!permission||r.deviceId==='communications'||(r.deviceId==='default'&&rows.some(i=>i.kind==='audioinput'&&i.deviceId!=='default'&&i.deviceId!=='communications'))):(!sinks.includes(r)||!('setSinkId' in HTMLMediaElement.prototype)))continue;
   next.push({id:await audioId(r.kind+r.deviceId),type:input?'i':'o',label:(r.label||(input?'Микрофон':'Выход')).slice(0,32),raw:r.deviceId})
 }
 if(version!==deviceVersion||!running)return;
 // Leave room for outputs even when the browser enumerates many microphones first.
 const inputs=next.filter(d=>d.type==='i'),outputs=next.filter(d=>d.type==='o');
 const n=Math.min(inputs.length,Math.max(4,8-outputs.length));
 local=outputs.slice(0,8-n).concat(inputs.slice(0,n));cycle=0;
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
 const owner=context;
 if(!running||!owner)return;
 if(dev.type==='o'){
   const sink=context.createMediaStreamDestination(), audio=new Audio();audio.srcObject=sink.stream;
   try{
     if(dev.raw)await audio.setSinkId(dev.raw);
     if(running&&owner===context)await audio.play();
     if(running&&owner===context){active.set(dev.id,{sink,audio,at:0});return}
   }finally{if(!active.has(dev.id)){audio.pause();audio.srcObject=null;sink.disconnect()}}
   return
 }
 if(!permission||!running)return;
 const stream=await navigator.mediaDevices.getUserMedia({audio:{deviceId:dev.raw?{exact:dev.raw}:undefined,echoCancellation:true}});
 if(!running||!permission||owner!==context){stream.getTracks().forEach(t=>t.stop());return}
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
async function pump(session,owner){
 let last=null,lost=0;
 while(running && session===identity && context===owner){
   const req={op:'node',id:identity,listening:[...active.values()].some(v=>v.stream?.active),hearing:recordings.size>0};
   if(cycle++%7===0||!last){req.name=browserName();req.dev=local.map(d=>[d.id,d.label,d.type]);req.note=browserNote}
   req.voice=[];
   for(const [id,r] of recordings)if(r.cid){
     if(performance.now()-r.start>18000){recordings.delete(id);continue}
     req.voice.push([id,r.cid,Math.floor(performance.now()-r.start),r.done?.byteLength||0]);
     if(r.done&&last?.mic===id&&last.take===r.cid&&last.offset<r.done.byteLength){
       req.clip=r.cid;req.offset=last.offset;req.data=btoa(String.fromCharCode(...new Uint8Array(r.done.buffer).subarray(req.offset,req.offset+2048)))
     }
   }
   try{
     const r=await post(req);if(!running||identity!==session||context!==owner)break;
     lost=0;last=r;paused=r.pause;
     for(const [id,clip] of recordings)if(r.discard?.includes(clip.cid))recordings.delete(id);
     if(paused)recordings.clear();
     for(const id of active.keys())if(!r.use.includes(id)||!local.some(dev=>dev.id===id))stopDevice(id);
     for(const d of local)if(r.use.includes(d.id)&&!active.has(d.id)){
       try{await activate(d);browserNote=''}catch(e){browserNote='Нет доступа к '+d.label;localNote(browserNote)}
     }
     if(r.pcm&&running&&context===owner)play(r.pcm);
   }catch(e){last=null;if(++lost>3){for(const id of active.keys())stopDevice(id);localNote('Нет связи с платой. Запись остановлена.')}}
   await new Promise(resolve=>setTimeout(resolve,last?.take?12:last?.pcm?38:active.size?95:450))
 }
}
async function share(mic){
 try{
   if(!canShare||!navigator.mediaDevices)throw Error('Разрешения доступны на доверенной HTTPS-странице платы.');
   if(!context){
     context=new AudioContext();
   }
   const owner=context;await owner.resume();
   if(context!==owner)return false;
   if(mic&&!workletReady){
     const work='class Capture extends AudioWorkletProcessor{constructor(){super();this.sum=0;this.n=0;this.phase=0;this.out=new Float32Array(400);this.i=0}process(inputs){for(const x of inputs[0][0]||[]){this.sum+=x;this.n++;this.phase+=8000;if(this.phase>=sampleRate){this.phase-=sampleRate;this.out[this.i++]=this.sum/this.n;this.n=this.sum=0;if(this.i===400){this.port.postMessage(this.out);this.i=0}}}return true}}registerProcessor("jarviceCapture",Capture)';
     const url=URL.createObjectURL(new Blob([work],{type:'application/javascript'}));
     try{await owner.audioWorklet.addModule(url);if(context!==owner)return false;workletReady=true}finally{URL.revokeObjectURL(url)}
   }
   if(mic){
     const s=await navigator.mediaDevices.getUserMedia({audio:true});s.getTracks().forEach(t=>t.stop());if(context!==owner)return false;permission=true
   }
   if(!running){
     identity=browserId;running=visibleHere=true;
     navigator.mediaDevices.addEventListener('devicechange',devices);
     await devices();if(context!==owner)return false;pump(identity,owner)
   }else await devices();
   $('leave').hidden=false;localNote('Устройство в сети. Отметьте нужные входы и выходы. Отключение останавливает запись.');
   return true
 }catch(e){if(running&&!local.length)leave();localNote(e.message);return false}
}
function leave(){
 visibleHere=false;workletReady=false;approvedSink=null;deviceVersion++;running=false;permission=false;identity='';for(const id of active.keys())stopDevice(id);
 navigator.mediaDevices?.removeEventListener('devicechange',devices);recordings.clear();local=[];
 if(context)context.close();context=null;$('leave').hidden=true;localNote('Устройство отключено.')
}
$('share').onclick=()=>share(false);$('record').onclick=()=>share(true);$('leave').onclick=leave;
window.addEventListener('pagehide',leave);
if(!canShare){
 for(const id of ['share','record','nickname'])$(id).disabled=true;
 localNote('Для добавления звука браузера откройте HTTPS-сайт самой платы.')
}

// The BLE path remains usable in an open tab even when the router disappears.
const bleUuid=n=>'2ac0110'+n+'-ad10-4ffb-80a1-5e9336f8ca00';
const bleWait=ms=>new Promise(resolve=>setTimeout(resolve,ms));
let gattDevice=null,blePipe=null,bleSeq=0,bleWorking=false,bleTicket=0,bleCodeTimer=0;
function showBLE(d){
 const state=d.bleState||'off',on=!['off','failed'].includes(state);
 $('bleState').textContent=({off:'Выключено',starting:'Запускаю…',waiting:'Ожидаю сопряжения',linked:'Подключено',closing:'Завершаю…',failed:'Не удалось включить BLE'})[state]||'Выключено';
 $('bleStart').disabled=on||d.busy||d.scanning||d.connecting||(!wired&&location.protocol!=='https:');
 $('bleStop').disabled=!on&&!blePipe;
 $('bleConnect').disabled=!navigator.bluetooth||!!blePipe||state!=='waiting';
 if(!on||state==='linked')clearPin();
 if(state==='waiting'&&!$('blePin').hidden)bleMsg('Выберите Jarvice-C3 в окне Bluetooth.');
 if(state==='failed')bleMsg('Завершите другие операции, закройте лишние вкладки сайта и повторите запуск.')
}
function clearPin(){
 clearTimeout(bleCodeTimer);$('blePin').textContent='';$('blePin').hidden=true
}
function bleMsg(t){$('bleNote').textContent=t}
$('bleHelp').textContent=navigator.bluetooth?'Код виден только в открывшей сеанс вкладке. При смене Wi-Fi используйте форму в этом разделе.':'В этом браузере нет Web Bluetooth. Для прямого соединения используйте поддерживаемый Chrome или Edge. Открыть сеанс для другого устройства можно и здесь.';
$('bleConnect').disabled=true;
$('bleStart').onclick=async()=>{
 $('bleStart').disabled=true;
 try{
   const r=await post({op:'bleStart'});
   if(!/^[0-9]{6}$/.test(String(r.pin)))throw Error('Плата не подтвердила запуск.');
   $('blePin').hidden=false;$('blePin').textContent='Код сопряжения · '+r.pin;
   bleCodeTimer=setTimeout(clearPin,300000);bleMsg('Жду включения Bluetooth LE…');
   await bleWait(1600);await send({op:'status'})
 }catch(e){bleMsg(e.message);$('bleStart').disabled=false}
};
function dropBLE(){
 const dev=gattDevice;gattDevice=null;blePipe=null;bleTicket++;bleWorking=false;clearPin();
 if(dev?.gatt?.connected)dev.gatt.disconnect();
 $('bleTools').hidden=true;$('blePass').value='';$('bleText').value='';bleMsg('Связь по Bluetooth завершена.');
 $('bleState').textContent='Отключено';$('bleStop').disabled=true
}
async function bleCall(op,fields={}){
 const pipe=blePipe;if(!pipe)throw Error('Подключитесь к плате по Bluetooth.');
 const seq=++bleSeq,buf=new TextEncoder().encode(JSON.stringify({...fields,op,seq})+'\n');
 if(buf.length>1025)throw Error('Сократите команду до 1024 байт вместе со служебными полями.');
 for(let i=0;i<buf.length;i+=20){
   if(pipe!==blePipe)throw Error('Сеанс закрыт.');
   await pipe.rx.writeValueWithResponse(buf.slice(i,i+20))
 }
 for(let i=0;i<40;i++){
   await bleWait(70);
   if(pipe!==blePipe)throw Error('Сеанс закрыт.');
   const r=JSON.parse(new TextDecoder().decode(await pipe.tx.readValue()));
   if(r.seq!==seq)continue;
   if(!r.ok)throw Error(r.message||'Плата отклонила запрос.');
   return r
 }
 throw Error('Нет ответа по Bluetooth. Проверьте состояние перед повтором.')
}
async function bleAction(op,fields={}){
 if(bleWorking&&op!=='stop')return;
 if(op==='stop'&&bleWorking){bleTicket++;while(bleWorking&&blePipe)await bleWait(35)}
 const ticket=++bleTicket;bleWorking=true;
 const list=op==='scan'||op==='wifi';
 try{
   let r=await bleCall(op,{...fields,list});
   if(op==='wifi')$('blePass').value='';
   while(ticket===bleTicket && (r.connecting||r.scanning||r.busy)){
     bleMsg(r.connecting?'Подключаюсь к Wi-Fi…':r.scanning?'Ищу сети…':'Выполняю команду…');
     await bleWait(900);if(ticket!==bleTicket)return;
     r=await bleCall('status',{list})
   }
   if(ticket!==bleTicket)return;
   if(list){
     const names=[...(r.networks||[])];
     while(r.more&&names.length<20){r=await bleCall('status',{list:true,offset:names.length});if(!r.networks?.length)break;names.push(...r.networks)}
     $('bleNetworks').replaceChildren(new Option('Введите имя вручную',''),...names.map(n=>new Option(n,n)));
     bleMsg((r.note||'Проверка завершена.')+(r.ip?' · '+r.ip:''))
   }else{
     let value=r.result||'';
     for(let i=0;r.more&&i<32;i++){r=await bleCall('status',{offset:r.next});value+=r.result||''}
     bleMsg(value||'Плата отвечает.')
   }
 }catch(e){bleMsg(e.message)}finally{bleWorking=false}
}
$('bleConnect').onclick=async()=>{
 if(!navigator.bluetooth||gattDevice)return;
 try{
   const device=await navigator.bluetooth.requestDevice({filters:[{services:[bleUuid(0)]}]});
   gattDevice=device;
   device.addEventListener('gattserverdisconnected',()=>{if(gattDevice===device)dropBLE()},{once:true});
   bleMsg('Подтвердите код в окне системы.');
   const server=await device.gatt.connect(),svc=await server.getPrimaryService(bleUuid(0));
   const rx=await svc.getCharacteristic(bleUuid(1)),tx=await svc.getCharacteristic(bleUuid(2));
   await tx.readValue();
   if(gattDevice!==device||!device.gatt.connected)return;
   blePipe={rx,tx};$('bleTools').hidden=false;clearPin();
   $('bleConnect').disabled=true;$('bleState').textContent='Подключено';$('bleStop').disabled=false;bleMsg('Подключено к Jarvice-C3. Можно менять Wi-Fi.')
 }catch(e){
   if(!gattDevice&&e.name==='NotFoundError'){bleMsg('Выбор отменён. Можно снова выбрать Jarvice-C3.');return}
   dropBLE();bleMsg('Не удалось подключиться. Проверьте разрешение Bluetooth и код сопряжения.')}
};
$('bleStop').onclick=async()=>{
 const attached=!!blePipe;dropBLE();
 if(!attached)try{await post({op:'bleStop'})}catch(e){bleMsg(e.message)}
};
$('bleTest').onclick=()=>bleAction('run',{text:'Джарвис, проверка связи'});
$('bleCancel').onclick=()=>bleAction('stop');
$('bleAsk').onsubmit=e=>{e.preventDefault();bleAction('run',{text:$('bleText').value})};
$('bleNetworks').onchange=()=>{$('bleSsid').value=$('bleNetworks').value};
$('bleScan').onclick=()=>bleAction('scan');
$('bleWifi').onsubmit=e=>{e.preventDefault();bleAction('wifi',{ssid:$('bleSsid').value,password:$('blePass').value})};
window.addEventListener('pagehide',dropBLE);
async function poll(){if(!document.hidden&&await send({op:'status'})&&!$('submit').disabled)await refresh();
 setTimeout(poll,wired&&$('join').disabled?1400:$('submit').disabled?7000:shade.open&&pane==='connections'?1200:3500)
}
if(location.hash==='#speechAccess')$('speechAccess').open=true;
followHash();signInReturn().finally(poll);
</script></body></html>)page";
