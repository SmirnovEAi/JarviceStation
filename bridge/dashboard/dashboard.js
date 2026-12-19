"use strict";

const byId = id => document.getElementById(id);
const catalog = {
  house: {name:"Дом", description:"Музыка, телевизор, свет и климат", children:{
    music:{name:"Музыка", description:"Яндекс Музыка и аудиовыход", methods:[
      ["Джарвис, Spotify","название трека"],["Джарвис, YouTube Music","название трека"],["Поиск трека","Яндекс Музыка · search"],["Воспроизведение","Яндекс Музыка · tracks_download_info"],
      ["Следующий трек","Локальная очередь результатов"],["Стоп и тест звука","POST /stop · POST /tone"],
      ["Статус","GET /playback"]]},
    tv:{name:"Телевизор", description:"Яндекс ТВ и Сбер ТВ · питание и громкость", home:true},
    lights:{name:"Свет", description:"Питание, яркость и цвет", home:true},
    climate:{name:"Климат", description:"Температура, режим и питание", home:true},
    routines:{name:"Устройства", description:"Состояние и управление через Дом с Алисой", home:true}
  }},
  agents:{name:"Агенты", description:"ChatGPT, Codex и Claude", children:{
    code:{name:"Codex и ПК", description:"Задания и состояние компьютера", methods:[
      ["ДжарвисCode","проверь изменения проекта"],["Джарвис","статус ПК · результат кода · включи ПК · заблокируй ПК"]]},
    openai:{name:"ChatGPT API", description:"Вопросы и работа с текстом", methods:[["ДжарвисGPT","объясни, как работает ESP32"]]},
    claude:{name:"Claude API", description:"Вопросы, тексты и анализ", methods:[["Запрос к модели","POST /v1/messages"]]}
  }},
  service:{name:"Мост", description:"Диагностика, локальные файлы и HTTP API", children:{
    bridge:{name:"Диагностика", description:"Состояние и свои HTTP-методы", methods:[
      ["Проверка связи","POST /run"],["Локальные файлы","ffplay"],["Свои методы","GET · POST · PUT · PATCH · DELETE"]]}
  }}
};
const homeMethods = [["Список устройств","GET /v1.0/user/info"],["Состояние устройства","GET /v1.0/devices/{id}"],
  ["Управление","POST /v1.0/devices/actions"]];
const actionTypes = {
  music:"Яндекс Музыка · поиск", music_next:"Музыка · следующий трек", stop:"Музыка · остановить",
  http:"HTTP API / Дом с Алисой", claude:"Claude API", file:"Локальный аудиофайл", demo:"Проверка связи"
};
let profile = {}, config, area, subsection;
const page = byId("page");
const status = byId("voice-status");

function element(tag, value) {
  const item = document.createElement(tag);
  if (value !== undefined) item.textContent = value;
  return item;
}

async function request(path, data, extra = {}) {
  const options = {cache:"no-store"};
  if (data !== undefined) Object.assign(options, {method:"POST",
    headers:{"X-SmartBoard":"1", "Content-Type":data instanceof Blob ? "application/octet-stream" : "application/json", ...extra},
    body:data instanceof Blob ? data : JSON.stringify(data)});
  const response = await fetch(path, options);
  const result = await response.json();
  if (result.semantic_state) showSearchState(result.semantic_state);
  if (!response.ok) throw Error(result.message || "Ошибка " + response.status);
  if (result.speaking && !reading) monitorSpeech();
  if (result.speech_error) speechStatus.textContent = result.speech_error;
  return result;
}

let searchTimer;
function showSearchState(state) {
  clearTimeout(searchTimer);
  const note = byId("search-state");
  note.hidden = state === "idle" || (state === "ready" && note.hidden);
  if (state === "loading") {
    note.textContent = "Загружаю поиск по смыслу. Точные команды уже работают.";
    // Refresh only readiness. Never replay a command, especially after a delay.
    searchTimer = setTimeout(() => request("/profile").catch(() => {
      note.textContent = "Не удалось проверить готовность поиска. Обновите страницу.";
    }), 2000);
  } else if (state === "error") {
    note.textContent = "Поиск по смыслу недоступен. Точные команды работают.";
  } else {
    note.textContent = "Поиск по смыслу готов.";
  }
}

function output(result) {
  byId("output").textContent = [result.text, result.action, result.message].filter(Boolean).join("\n");
  const link = byId("track");
  link.hidden = true;
  if (result.link) {
    const url = new URL(result.link);
    if (["https://music.yandex.ru","https://open.spotify.com","https://music.youtube.com"].includes(url.origin)) {
      link.href = url.href;
      link.hidden = false;
    }
  }
}

async function show(path, data) {
  try { output(await request(path, data)); } catch (error) { output({message:error.message}); }
}

function button(name, handler, className = "alt") {
  const item = element("button", name);
  item.type = "button";
  item.className = className;
  item.onclick = handler;
  return item;
}
function cards(items, choose) {
  const grid = element("div");
  grid.className = "grid";
  for (const [key, item] of Object.entries(items)) {
    const card = button("", () => choose(key), "card");
    card.append(element("strong", item.name), element("span", item.description));
    grid.append(card);
  }
  return grid;
}
function openArea(key, child) {
  area = key;
  subsection = child;
  render();
}
function render() {
  const crumb = byId("crumb");
  crumb.replaceChildren();
  page.replaceChildren();
  if (!area) {
    page.append(cards(catalog, key => openArea(key)));
    return;
  }
  crumb.append(button("Сферы", () => openArea()));
  if (subsection) crumb.append(button(catalog[area].name, () => openArea(area)));
  if (!subsection) {
    page.append(cards(catalog[area].children, child => openArea(area, child)));
    return;
  }
  const item = catalog[area].children[subsection];
  const surface = element("div");
  surface.className = "surface";
  surface.append(element("h2", item.name));
  for (const [name, endpoint] of item.methods || homeMethods) {
    const method = element("div", name + " · ");
    method.className = "method";
    method.append(element("code", endpoint));
    surface.append(method);
  }
  if (subsection === "music" || subsection === "bridge") {
    surface.append(button("Проверить звук", () => show("/tone", {})),
                   button("Статус звука", () => show("/playback")),
                   button("Остановить", () => show("/stop", {})));
  }
  if (subsection === "tv") surface.append(element("p","Джарвис, Яндекс ТВ громче · Джарвис, Сбер ТВ тише. Также доступны включи, выключи, без звука и верни звук."));
  if (config && !["code", "openai"].includes(subsection)) {
    const actions = config.actions.filter(action => (action.section || inferSection(action)) === subsection);
    surface.append(element("h3", "Голосовые и текстовые команды"));
    for (const action of actions) {
      const row = element("p");
      row.append(button(action.name, () => editAction(surface, action)));
      row.append(element("small", action.phrases.join(" · ")));
      surface.append(row);
    }
    surface.append(button("Добавить команду", () => editAction(surface)));
  }
  page.append(surface);
}
function inferSection(action) {
  if (action.kind.startsWith("music") || action.kind === "stop") return "music";
  if (action.url?.startsWith("https://api.iot.yandex.net")) return "routines";
  return ["openai","claude"].includes(action.kind) ? action.kind : "bridge";
}
function field(form, label, name, value = "", options) {
  const wrapper = element("label", label + " ");
  const item = element(options?.length ? "select" : name === "phrases" || name === "body" ? "textarea" : "input");
  item.name = name;
  if (options) for (const [key, text] of options) {
    const option = element("option", text);
    option.value = key;
    item.append(option);
  }
  item.value = value ?? "";
  wrapper.append(item);
  form.append(wrapper);
  return item;
}
function checkbox(form, label, name, value) {
  const wrapper = element("label");
  const item = element("input");
  item.type = "checkbox"; item.name = name; item.checked = value;
  wrapper.append(item, " " + label);
  form.append(wrapper);
  return item;
}
async function saveConfig(changes) {
  config = await request("/config", {threshold:config.threshold, actions:config.actions, ...changes});
}

function editAction(surface, original) {
  surface.querySelector("form")?.remove();
  const action = original || {kind:subsection === "music" ? "music" : (actionTypes[subsection] ? subsection : "http"),
    mode:["music","openai","claude"].includes(subsection) ? "append" : "fixed", match:"prefix", play:true};
  const form = element("form");
  const box = element("fieldset");
  box.append(element("legend", "Команда"));
  field(box, "Название", "name", action.name);
  const kind = field(box, "Действие", "kind", action.kind, Object.entries(actionTypes));
  field(box, "Фразы запуска, по одной на строку", "phrases", action.phrases?.join("\n"));
  const mode = field(box, "Команда", "mode", action.mode || "fixed",
    [["fixed","Недополняемая"],["append","Дополняемая текстом"]]);
  const match = field(box,"Распознавание фразы","match",action.match || "similarity",
    [["prefix","Точное совпадение / начало команды"],["similarity","Косинусное сходство"]]);
  const query = field(box,"Запрос к Музыке","query",action.query);
  const prompt = field(box,"Запрос к агенту","prompt",action.prompt);
  const play = checkbox(box,"Воспроизводить найденный трек","play",action.play !== false);
  const immediate = checkbox(box,"Выполнять устойчивую команду сразу после проверки голоса","immediate",action.immediate);
  const file = field(box,"Аудиофайл","file",action.file);
  const method = field(box,"HTTP-метод","method",action.method || "GET",
    ["GET","POST","PUT","PATCH","DELETE"].map(value => [value,value]));
  const url = field(box,"URL","url",action.url);
  const body = field(box,"JSON-тело","body",action.body == null ? "" : JSON.stringify(action.body, null, 2));
  function refresh() {
    const agent = ["openai","claude"].includes(kind.value);
    const music = kind.value === "music";
    mode.parentElement.hidden = !music && !agent;
    if (!music && !agent) mode.value = "fixed";
    query.parentElement.hidden = !music || mode.value !== "fixed";
    prompt.parentElement.hidden = !agent || mode.value !== "fixed";
    play.parentElement.hidden = !music;
    immediate.parentElement.hidden = mode.value !== "fixed";
    file.parentElement.hidden = kind.value !== "file";
    [method,url,body].forEach(item => item.parentElement.hidden = kind.value !== "http");
  }
  kind.onchange = mode.onchange = refresh;
  refresh();
  async function saveActions(actions) {
    try { await saveConfig({actions}); render(); }
    catch (error) { output({message:error.message}); }
  }
  form.onsubmit = event => {
    event.preventDefault();
    const data = Object.fromEntries(new FormData(form));
    data.phrases = data.phrases.split("\n").map(line => line.trim()).filter(Boolean);
    data.play = play.checked;
    data.immediate = immediate.checked;
    data.section = subsection;
    try { data.body = data.kind === "http" && body.value.trim() ? JSON.parse(body.value) : null; }
    catch (error) { output({message:"Проверьте JSON: " + error.message}); return; }
    saveActions(original ? config.actions.map(item => item === original ? data : item) : [...config.actions, data]);
  };
  const submit = element("button", "Сохранить");
  box.append(submit, button("Отмена", () => form.remove()));
  if (original) box.append(button("Удалить", () => saveActions(config.actions.filter(item => item !== original))));
  form.append(box);
  surface.append(form);
  form.scrollIntoView({block:"nearest"});
}

function settingsPage() {
  byId("crumb").replaceChildren();
  page.replaceChildren();
  const form = element("form");
  form.className = "surface";
  form.append(element("h2","Настройки"), element("p","Доступ: admin — команды и настройки, operator — команды."));
  if (config.storage === "usb") form.append(element("p", "Настройки сохраняются на плате по USB."));
  const auth = element("fieldset");
  auth.append(element("legend", "ChatGPT"), element("p", config.chatgpt.connected ?
    "Аккаунт подключён. Команда «ДжарвисGPT» использует ваш план." : config.chatgpt.enabled ? "Войдите, чтобы отправлять вопросы со станции." : "Аккаунт не подключён. Можно использовать отдельный API-ключ и модель."));
  const local = location.hostname === "127.0.0.1" && location.protocol === "http:";
  if (config.chatgpt.enabled && local) {
    auth.append(button("Continue with ChatGPT", async () => {
      try { location.assign((await request("/auth/start", {})).url); }
      catch (error) { output({message:error.message}); }
    }));
    if (config.chatgpt.connected) auth.append(button("Выйти из ChatGPT", async () => {
      try { output(await request("/auth/disconnect", {})); config = await request("/config"); settingsPage(); }
      catch (error) { output({message:error.message}); }
    }));
  } else {
    auth.append(element("small", config.chatgpt.enabled ?
      "Для входа откройте панель на 127.0.0.1 по HTTP в браузере компьютера с мостом." :
      "Для входа через ChatGPT запустите мост с USB-хранилищем C3 и режимом ChatGPT."));
  }
  form.append(auth);
  const assistant = field(form,"Имя ассистента","assistant_name",config.assistant_name);
  const speaker = field(form,"Проверка говорящего","speaker_mode",config.speaker_mode,
    [["verified","Проверять смену голоса"],["one_speaker","Один говорящий"]]);
  form.append(element("small", "В режиме одного говорящего произносите имя и команду одной фразой. При нескольких людях включите проверку смены голоса."));
  const threshold = field(form,"Порог сходства, %","threshold",config.threshold);
  threshold.type = "number"; threshold.min = 0; threshold.max = 100; threshold.required = true;
  const client = field(form,"Яндекс OAuth Client ID","client_id",config.client_id);
  const secret = field(form,"Яндекс OAuth Client Secret","client_secret");
  const music = field(form,"OAuth-токен Музыки","access_token");
  secret.type = music.type = "password";
  secret.placeholder = config.has_secret ? "Сохранён" : "";
  music.placeholder = config.has_token ? "Сохранён" : "";
  const variables = element("fieldset");
  variables.append(element("legend","Параметры моста и API"));
  const editable = [];
  for (const [name,value] of Object.entries(config.environment)) {
    const input = field(variables,name,name,value);
    input.disabled = config.environment_locked.includes(name);
    if (!input.disabled) editable.push(input);
  }
  for (const [name,set] of Object.entries(config.private_set)) {
    const input = field(variables,name,name);
    input.type = "password";
    input.placeholder = set ? "Сохранён" : "";
    input.disabled = config.environment_locked.includes(name);
    if (!input.disabled) editable.push(input);
  }
  variables.append(element("small","Ключ платы, Wi-Fi и TLS настраиваются локально. Переменные процесса имеют приоритет."));
  form.append(variables, element("button","Сохранить"));
  form.onsubmit = async event => {
    event.preventDefault();
    try {
      const settings = {assistant_name:assistant.value, threshold:Number(threshold.value), client_id:client.value,
        speaker_mode:speaker.value};
      if (secret.value) settings.client_secret = secret.value;
      if (music.value) settings.access_token = music.value;
      const environment = Object.fromEntries(editable.filter(input => input.type !== "password" || input.value)
        .map(input => [input.name,input.value]));
      await saveConfig(settings);
      config = await request("/settings", environment);
      updateName(config.assistant_name);
      showSpeakerMode(config.speaker_mode);
      settingsPage();
      output({message:"Настройки сохранены."});
    } catch (error) { output({message:error.message}); }
  };
  const access = element("form");
  access.className = "surface";
  access.append(element("h2","Учётные записи"));
  const role = field(access,"Уровень доступа","role","operator",
    [["admin","Администратор"],["operator","Оператор"]]);
  const login = field(access,"Логин","login",config.accounts.operator || "operator");
  role.onchange = () => { login.value = config.accounts[role.value] || role.value; };
  const password = field(access,"Новый пароль","password");
  password.type = "password"; password.minLength = 12; password.autocomplete = "new-password"; password.required = true;
  access.append(element("small","Пароль панели на самой плате задаётся отдельно."),
                element("button","Сохранить учётную запись"));
  access.onsubmit = async event => {
    event.preventDefault();
    try {
      output(await request("/accounts", {[role.value]:{login:login.value,password:password.value}}));
      config.accounts[role.value] = login.value;
      password.value = "";
    } catch (error) { output({message:error.message}); }
  };
  page.append(form, access);
  if (config.history.length) {
    const history = element("section");
    history.className = "surface";
    history.append(element("h2", "Недавние команды"));
    const list = element("ul");
    for (const command of [...config.history].reverse()) list.append(element("li", command));
    history.append(list);
    page.append(history);
  }
}

function updateName(name) {
  byId("title").textContent = name;
  byId("command").placeholder = name + ", включи песню…";
}

function showSpeakerMode(value) {
  byId("speaker-info").textContent = value === "one_speaker"
    ? "Один говорящий: произносите имя и команду одной фразой." : "Включена проверка смены голоса.";
}

let capture = null, opening = null;
const mic = byId("mic"), mode = byId("voice-mode");
const stopSpeech = byId("stop-speech"), speechStatus = byId("speech-status");
let reading = false;

async function monitorSpeech() {
  reading = true;
  stopSpeech.hidden = false;
  speechStatus.textContent = "ДжарвисGPT говорит. Голосовой ввод на паузе.";
  if (capture) {
    // Discard unfinished and queued microphone chunks before listening again.
    capture.ignoreBefore = ++capture.generation;
    capture.pieces = []; capture.head = []; capture.voiced = false;
    capture.silence = 0; capture.sentAt = 0;
  }
  try {
    let state;
    do {
      await new Promise(resolve => setTimeout(resolve, 450));
      state = await request("/speech");
    } while (state.speaking);
    speechStatus.textContent = state.speech_error || "";
    if (capture) status.textContent = capture.mode === "always" ? "Жду имя ассистента." : "Микрофон включён.";
  } catch {
    speechStatus.textContent = "Не удалось проверить состояние озвучки.";
  } finally {
    reading = false;
    stopSpeech.hidden = true;
  }
}

stopSpeech.onclick = async () => {
  try { await request("/speech/stop", {}); }
  catch (error) { speechStatus.textContent = error.message; }
};

async function startCapture(activeMode) {
  if (capture || opening) return;
  if (!navigator.mediaDevices?.getUserMedia) {
    status.textContent = "Для микрофона откройте панель по HTTPS или на localhost.";
    return;
  }
  const state = {mode:activeMode, id:crypto.randomUUID(), pieces:[], head:[], voiced:false, silence:0,
    sentAt:0, serial:Promise.resolve(), generation:0, ignoreBefore:0, stopped:false, inFlight:false};
  opening = state;
  try {
    state.stream = await navigator.mediaDevices.getUserMedia({audio:{channelCount:1, echoCancellation:true,
      noiseSuppression:true}});
    if (state.stopped) { state.stream.getTracks().forEach(track => track.stop()); return; }
    state.context = new AudioContext();
    await state.context.audioWorklet.addModule("/audio-worklet.js");
    if (state.stopped) { await state.context.close(); return; }
    const source = state.context.createMediaStreamSource(state.stream);
    const recorder = new AudioWorkletNode(state.context, "command-microphone");
    source.connect(recorder).connect(state.context.destination);
    recorder.port.onmessage = ({data}) => receive(state, data);
    await state.context.resume();
    capture = state;
    mic.setAttribute("aria-pressed","true");
    status.textContent = activeMode === "always" ? "Жду имя ассистента." : "Микрофон включён.";
    mic.textContent = "Остановить микрофон";
  } catch (error) {
    state.stream?.getTracks().forEach(track => track.stop());
    if (state.context?.state !== "closed") state.context?.close().catch(() => {});
    status.textContent = "Микрофон недоступен: " + error.message;
  } finally { opening = null; }
}

function submitAudio(state, final) {
  if (!state.voiced || (!final && state.inFlight)) return;
  const generation = state.generation;
  const blob = new Blob(state.pieces, {type:"application/octet-stream"});
  if (final) {
    state.pieces = []; state.voiced = false; state.silence = 0; state.sentAt = 0; state.head = []; state.generation++;
  }
  state.inFlight = true;
  state.serial = state.serial.then(async () => {
    if (reading || generation < state.ignoreBefore || state.completed === generation) return;
    const result = await request("/voice-stream", blob, {"X-Voice-Session":state.id,"X-Voice-Final":final ? "1" : "0"});
    if (result.executed) {
      state.completed = generation;
      if (state.generation === generation) {
        state.pieces = []; state.voiced = false; state.silence = 0; state.head = [];
        state.sentAt = 0; state.generation++;
      }
      output(result);
      if (state.mode !== "always" && capture === state) stopCapture(false);
    }
    status.textContent = result.executed ? "" : result.message || "";
  }).catch(error => { status.textContent = error.message; })
    .finally(() => { state.inFlight = false; });
}

function receive(state, samples) {
  if (state.stopped || reading) return;
  const rms = Math.sqrt(samples.reduce((sum, sample) => sum + sample * sample, 0) / samples.length);
  const audible = rms > 380;
  if (!state.voiced && !audible) {
    state.head = [...state.head.slice(-2), samples];
    return;
  }
  if (!state.voiced) {
    state.voiced = true;
    state.pieces = state.head;
  }
  state.pieces.push(samples);
  state.silence = audible ? 0 : state.silence + 1;
  if ((state.silence >= 8 && state.mode !== "hold") || state.pieces.length >= 590) {
    submitAudio(state, true);
  } else if (state.pieces.length < 100 && state.pieces.length >= state.sentAt + 10 && !state.inFlight) {
    state.sentAt = state.pieces.length;
    submitAudio(state, false);
  }
}

function stopCapture(send = true) {
  const state = capture || opening;
  if (!state) return;
  if (send) submitAudio(state, true);
  state.stopped = true;
  state.stream?.getTracks().forEach(track => track.stop());
  if (state.context?.state !== "closed") state.context?.close().catch(() => {});
  capture = null;
  mic.setAttribute("aria-pressed","false");
  mic.textContent = mode.value === "hold" ? "Зажмите для записи" : "Включить микрофон";
  status.textContent = "";
}

function toggleCapture() {
  if (capture || opening) stopCapture();
  else startCapture(mode.value === "always" ? "always" : "click");
}
mic.addEventListener("pointerdown", event => {
  if (mode.value !== "hold") return;
  mic.setPointerCapture(event.pointerId);
  startCapture("hold");
});
["pointerup","pointercancel","lostpointercapture"].forEach(name => mic.addEventListener(name, () => {
  if (mode.value === "hold") stopCapture();
}));
mic.onclick = event => { if (mode.value !== "hold" || event.detail === 0) toggleCapture(); };
function showVoiceMode(value) {
  mode.value = value;
  mic.textContent = value === "hold" ? "Зажмите для записи" : "Включить микрофон";
}
mode.onchange = async () => {
  stopCapture(false);
  mode.disabled = true;
  try {
    const saved = await request("/preferences", {voice_mode:mode.value});
    profile.voice_mode = saved.voice_mode;
  } catch (error) { status.textContent = error.message; }
  finally { showVoiceMode(profile.voice_mode || "click"); mode.disabled = false; }
};
window.addEventListener("keydown", event => {
  if (event.code === "KeyV" && event.altKey && event.shiftKey && !event.repeat) {
    event.preventDefault();
    toggleCapture();
  }
});
window.addEventListener("smartboard-mic-shortcut", toggleCapture);
window.addEventListener("pagehide", () => stopCapture(false));
document.querySelectorAll("[data-prefix]").forEach(button => {
  button.onclick = () => {
    const input = byId("command");
    input.value = button.dataset.prefix + input.value.replace(/^Джарвис(?:GPT|Code)?(?:,\s*|\s+|$)/i, "");
    input.focus();
  };
});
byId("run").onsubmit = async event => {
  event.preventDefault();
  const submit = byId("submit-command");
  if (submit.disabled) return;
  submit.disabled = true;
  submit.textContent = "Выполняю…";
  output({message:"Жду ответ сервера…"});
  try {
    await show("/run", {text:byId("command").value});
  } finally {
    submit.disabled = false;
    submit.textContent = "Выполнить";
  }
};
byId("home").onclick = () => openArea();
byId("settings").onclick = async () => {
  try { config = await request("/config"); settingsPage(); }
  catch (error) { output({message:error.message}); }
};
request("/profile").then(async data => {
  profile = data;
  updateName(profile.assistant_name);
  showSpeakerMode(profile.speaker_mode);
  showVoiceMode(profile.voice_mode || "click");
  if (profile.role === "admin") {
    config = await request("/config");
    byId("settings").hidden = false;
  }
  render();
}).catch(error => output({message:error.message}));
