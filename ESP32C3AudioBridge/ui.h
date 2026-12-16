#pragma once
#include <Arduino.h>

const char UI[] PROGMEM = R"SMART(
<!doctype html>
<html lang="ru"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Умная плата · аудиомост</title>
<style>
*{box-sizing:border-box}body{font:16px/1.5 system-ui,sans-serif;margin:0;background:#f3f5f7;color:#172334}
main{max-width:760px;margin:auto;padding:24px 16px 60px}h1{font-size:2rem;margin:0 0 20px}
section,details{background:white;border:1px solid #d9e0e8;border-radius:12px;padding:16px;margin-bottom:14px}
h2{font-size:1.16rem;margin:0 0 10px}summary{cursor:pointer;font-weight:650}
label{display:block;margin:8px 0}input,textarea,select,button{font:inherit}
input,textarea,select{width:100%;border:1px solid #abb7c5;border-radius:6px;padding:7px;background:white;color:inherit}
button,a{touch-action:manipulation}button{background:#183d68;color:white;border:0;border-radius:6px;padding:8px 12px;margin:4px 6px 4px 0;cursor:pointer}
button:disabled{opacity:.5;cursor:default}.secondary{background:#e7edf4;color:#172334}
fieldset{margin:12px 0;border:1px solid #c9d3dd;border-radius:8px}pre{font:inherit;white-space:pre-wrap;overflow-wrap:anywhere;margin:8px 0}
small{display:block;color:#46556c;margin:6px 0}a{color:#124d8d}
</style>
<main>
<h1>Умная плата · аудиомост</h1>
<section>
<h2>Проверка команды</h2>
<form id="run"><label>Текст команды<input required maxlength="4096" id="command" placeholder="Джарвис, проверка связи"></label>
<button>Выполнить текст</button>
<button type="button" class="secondary" id="wake">Разбудить ПК по сети</button>
<small>Джарвис — управление · ДжарвисGPT — вопрос · ДжарвисCode — задача для ПК</small>

<button hidden type="button" id="tone" class="secondary">Проверить звук</button><button hidden type="button" id="playback" class="secondary">Статус аудио</button><button hidden type="button" id="stop" class="secondary">Остановить</button></form>
<pre id="output" role="status" aria-live="polite"></pre>
<a id="link" hidden target="_blank" rel="noopener noreferrer">Открыть трек</a>
</section>
<section><h2>Команды и API</h2>
<label>Порог косинусного сходства, %<input id="threshold" type="number" min="0" max="100" value="82" required></label>
<div id="actions"></div><button id="add" class="secondary">Добавить действие</button>
<button id="save">Сохранить настройки</button><small id="saved" role="status"></small>
</section>
<details><summary>Подключение Яндекса</summary>
<label>Client ID<input id="client_id" maxlength="2048" autocomplete="off"></label>
<label>Client Secret<input id="client_secret" type="password" maxlength="2048" autocomplete="new-password" placeholder="Оставьте пустым, чтобы сохранить старый"></label>
<label>Access token для Музыки<input id="access_token" type="password" maxlength="2048" autocomplete="new-password" placeholder="Оставьте пустым, чтобы сохранить старый"></label>
<label><input id="clear" type="checkbox" style="width:auto"> Удалить сохранённый токен при сохранении</label>
<small id="credentials"></small>
<p><button id="authorize" class="secondary">Открыть вход Яндекс ID</button></p>
<label>Код подтверждения<input id="code" maxlength="1024" autocomplete="off"></label>
<button id="exchange">Обменять код на токен</button>
<small>Чтобы применить Client ID, секрет или токен, нажмите «Сохранить настройки» выше. Для обмена кода используется сохранённое приложение.</small>
</details>
</main>
<template id="actionTemplate"><fieldset>
<label>Название<input name="name" maxlength="90" required></label>
<label>Фразы, по одной на строку<textarea name="phrases" rows="3" required></textarea></label>
<label>Тип<select name="kind"><option value="demo">Проверка связи</option><option value="music">Яндекс Музыка</option><option value="http">HTTP API</option><option value="file">Локальный аудиофайл</option></select></label>
<div data-kind="music"><label>Фиксированный поисковый запрос<input name="query" maxlength="160"></label><label><input style="width:auto" type="checkbox" name="play" checked> Воспроизвести найденный трек через аудиомост</label></div>
<div data-kind="file"><label>Имя файла из bridge/media<input name="file" maxlength="160" placeholder="demo.wav"></label></div>
<div data-kind="http"><label>Метод<select name="method"><option>GET</option><option>POST</option><option>PUT</option><option>PATCH</option><option>DELETE</option></select></label>
<label>URL<input name="url" type="url"></label><label>Тело JSON, если нужно<textarea name="body" rows="2"></textarea></label></div>
<button class="secondary" type="button" data-remove>Удалить</button>
</fieldset></template>
<script>
"use strict";
const id = key => document.getElementById(key);
let configLoaded = false;
async function request(path, data) {
  const options = {cache:"no-store"};
  if (data !== undefined) Object.assign(options, {method:"POST",
    headers:{"Content-Type":"application/json","X-SmartBoard":"1"},body:JSON.stringify(data)});
  const response = await fetch(path, options);
  if (!response.headers.get("content-type")?.includes("application/json")) throw Error("Плата вернула неожиданный ответ.");
  const result = await response.json();
  if (!response.ok) throw Error(result.message || "Ошибка HTTP " + response.status);
  return result;
}
function output(value) {
  id("output").textContent = [
    value.text && "Распознано: " + value.text,
    value.action && "Действие: " + value.action,
    value.score !== undefined && "Сходство: " + value.score + "%, порог: " + value.threshold + "%",
    value.message
  ].filter(Boolean).join("\n");
  id("link").hidden = true;
  if (typeof value.link === "string" && ["https://music.yandex.ru","https://open.spotify.com","https://music.youtube.com"].includes(new URL(value.link).origin)) {
    id("link").href = value.link;
    id("link").hidden = false;
  }
}
function addAction(action = {}) {
  const box = id("actionTemplate").content.firstElementChild.cloneNode(true);
  const field = name => box.querySelector('[name="'+name+'"]');
  if (action.kind && !Array.from(field("kind").options).some(o => o.value === action.kind)) {
    field("kind").add(new Option(action.kind, action.kind));
    box.dataset.saved = JSON.stringify(action);
    box.disabled = true;
  }
  for (const name of ["name","kind","query","method","url","file"]) if (action[name]) field(name).value = action[name];
  field("play").checked = action.play !== false;
  field("phrases").value = (action.phrases || []).join("\n");
  field("body").value = action.body == null ? "" : JSON.stringify(action.body);
  const refresh = () => box.querySelectorAll("[data-kind]").forEach(el => el.hidden = el.dataset.kind !== field("kind").value);
  field("kind").onchange = refresh;
  box.querySelector("[data-remove]").onclick = () => box.remove();
  refresh();
  id("actions").append(box);
}
function fields() {
  if (!configLoaded) throw Error("Сначала дождитесь загрузки настроек.");
  if (!id("threshold").reportValidity() || id("threshold").value === "") throw Error("Укажите порог.");
  const actions = [...id("actions").children].map(box => {
    if (box.dataset.saved) return JSON.parse(box.dataset.saved);
    const value = key => box.querySelector('[name="'+key+'"]').value.trim();
    const data = {name:value("name"),kind:value("kind"),phrases:value("phrases").split("\n").map(x=>x.trim()).filter(Boolean)};
    if (data.kind === "music") {
      data.query = value("query");
      data.play = box.querySelector('[name="play"]').checked;
    }
    if (data.kind === "file") data.file = value("file");
    if (data.kind === "http") {
      data.method = value("method");
      data.url = value("url");
      data.body = value("body") ? JSON.parse(value("body")) : null;
    }
    return data;
  });
  const data = {threshold:Number(id("threshold").value),actions,client_id:id("client_id").value};
  if (id("client_secret").value) data.client_secret = id("client_secret").value;
  if (id("clear").checked) data.access_token = "";
  else if (id("access_token").value) data.access_token = id("access_token").value;
  return data;
}
function secrets(data) {
  id("credentials").textContent = "Секрет: " + (data.has_secret ? "сохранён" : "пусто")
    + ". Токен: " + (data.has_token ? "сохранён" : "пусто") + ".";
  for (const key of ["client_secret","access_token"]) id(key).value = "";
  id("clear").checked = false;
}
async function show(path, payload) {
  try { output(await request(path, payload)); } catch (err) { output({message:err.message}); }
}
id("wake").onclick = () => show("/wake", {});
id("run").onsubmit = event => {event.preventDefault(); show("/run", {text:id("command").value});};
id("tone").onclick = () => show("/tone", {});
id("playback").onclick = () => show("/playback");
id("stop").onclick = () => show("/stop", {});
request("/capabilities").then(cap => {
  for (const key of ["tone","playback","stop"]) id(key).hidden = !cap.speaker;
}).catch(err => output({message:err.message}));
id("add").onclick = () => addAction();
id("save").onclick = async () => {
  try { secrets(await request("/config", fields())); id("saved").textContent = "Настройки сохранены."; }
  catch (err) { id("saved").textContent = err.message; }
};
id("authorize").onclick = () => {
  const client = id("client_id").value.trim();
  if (!client) return output({message:"Сначала укажите Client ID."});
  const url = new URL("https://oauth.yandex.ru/authorize");
  url.search = new URLSearchParams({response_type:"code",client_id:client,redirect_uri:"https://oauth.yandex.ru/verification_code"});
  window.open(url, "_blank", "noopener,noreferrer");
};
id("exchange").onclick = async () => {
  try {
    output(await request("/oauth", {code:id("code").value.trim()}));
    id("code").value = "";
    secrets(await request("/config"));
  } catch (err) { output({message:err.message}); }
};
request("/config").then(data => {
  if (data.storage === "usb") {
    id("actions").closest("section").hidden = true;
    id("credentials").closest("details").hidden = true;
    return;
  }
  id("threshold").value = data.threshold;
  id("client_id").value = data.client_id;
  data.actions.forEach(addAction);
  secrets(data);
  configLoaded = true;
}).catch(err => id("saved").textContent = err.message);
</script>
</html>
)SMART";
