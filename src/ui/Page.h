#pragma once

#include <Arduino.h>

// HTML намеренно хранится одной страницей в PROGMEM: нет LittleFS-ассетов,
// OTA обновляет всё целиком. Атрибуты — в одинарных кавычках.
static const char PAGE_HEAD[] PROGMEM = R"HTML(
<!doctype html>
<html lang='ru'>
<head>
<meta charset='utf-8'>
<meta name='viewport' content='width=device-width,initial-scale=1'>
<title>ClockVFD</title>
<style>
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:#101418;color:#e8eef5}
main{max-width:560px;margin:0 auto;padding:24px 16px 48px}
h1{font-size:22px;margin:0 0 4px}
.sub{color:#8fa3b8;font-size:13px;margin:0 0 20px}
.card{background:#18202a;border:1px solid #24303d;border-radius:12px;padding:16px;margin:0 0 14px}
fieldset{border:0;padding:0;margin:0}
legend{font-size:13px;text-transform:uppercase;letter-spacing:.06em;color:#7dd3fc;margin:0 0 8px}
label{display:block;font-size:13px;color:#b7c6d6;margin:10px 0 4px}
input,select{width:100%;padding:10px 12px;border-radius:8px;border:1px solid #2b3a4a;background:#0f151c;color:#e8eef5;font-size:15px}
input:focus,select:focus{outline:2px solid #2563eb;border-color:transparent}
input[type=checkbox]{width:auto;height:18px;margin:0 8px 0 0;vertical-align:-3px}
label.check{display:flex;align-items:center;gap:8px;margin:10px 0 6px;color:#e8eef5}
.hint{font-size:12px;color:#7890a6;margin:6px 0 0;line-height:1.4}
button{width:100%;margin-top:16px;padding:12px;border:0;border-radius:9px;background:#2563eb;color:#fff;font-size:15px;font-weight:600;cursor:pointer}
button:active{background:#1d4ed8}
button.secondary{background:#3b1d22;color:#fecaca;border:1px solid #7f1d1d;font-weight:500}
.err{background:#3b1d22;border:1px solid #7f1d1d;color:#fecaca;padding:10px 12px;border-radius:8px;font-size:13px;margin:0 0 12px}
a{color:#7dd3fc}
.foot{font-size:12px;color:#7890a6;margin-top:18px;display:flex;justify-content:space-between;gap:12px;flex-wrap:wrap}
details.help{margin:14px 0 0;border-top:1px solid #24303d;padding-top:10px}
details.help summary{cursor:pointer;color:#7dd3fc;font-size:13px;font-weight:500}
details.help ol,details.help ul{margin:8px 0 0 18px;padding:0;font-size:12.5px;color:#b7c6d6;line-height:1.5}
details.help li{margin:0 0 6px}
details.help code{background:#0f151c;border:1px solid #2b3a4a;border-radius:4px;padding:1px 4px;font-size:12px;color:#e8eef5}
details.help p{margin:10px 0 4px}
.dash{display:grid;grid-template-columns:repeat(auto-fit,minmax(132px,1fr));gap:8px}
.tile{background:#0f151c;border:1px solid #24303d;border-radius:10px;padding:9px 11px}
.tile .k{font-size:10.5px;text-transform:uppercase;letter-spacing:.05em;color:#7890a6}
.tile .v{font-size:17px;font-weight:600;margin-top:3px;word-break:break-word}
.tile .s{font-size:11.5px;color:#8fa3b8;margin-top:2px;word-break:break-word}
.cb{display:flex;gap:6px}
.cb input{flex:1;min-width:0}
.ib{width:38px;flex:0 0 38px;margin:0;padding:0;background:#22303f;border:1px solid #2b3a4a;border-radius:8px;color:#e8eef5;cursor:pointer}
.dl{list-style:none;margin:6px 0 0;padding:0;max-height:170px;overflow:auto;border:1px solid #2b3a4a;border-radius:8px;background:#0f151c}
.dl li{padding:7px 10px;font-size:13px;cursor:pointer}
.dl li:hover{background:#18222e}
.dl .r{float:right;color:#7890a6}
</style>
</head>
<body>
<main>
<h1>ClockVFD</h1>
<p class='sub'>Настройки часов на VFD</p>
)HTML";

// Подсказка в блоке «Home Assistant»: как связать часы с HA без правки конфигов.
static const char PAGE_HELP_HA[] PROGMEM = R"HTML(
<details class='help'>
<summary>Как пользоваться вместе с Home Assistant</summary>
<ol>
<li><b>Логин и пароль</b> нужны только если брокер требует авторизацию. Если Mosquitto
разрешает анонимный вход, оба поля можно оставить пустыми — пользователя создавать не нужно.
Если вход по паролю: в Home Assistant <b>Настройки &rarr; Люди &rarr; Пользователи &rarr;
Добавить пользователя</b> (например <code>clockvfd</code>), включите «Разрешить вход».</li>
<li>Здесь укажите адрес Home Assistant (брокер Mosquitto обычно на том же хосте),
порт <code>1883</code> и, при необходимости, логин с паролем. Базовый топик можно
оставить <code>clockvfd</code>.</li>
<li>Нажмите «Сохранить» — перезагрузка не нужна, часы подключатся сразу.
Проверка: плитка <b>Home Assistant</b> в дашборде выше должна показать
<code>connected</code>.</li>
<li>В Home Assistant: <b>Настройки &rarr; Устройства и службы &rarr; MQTT</b> &rarr;
«Обнаружено: ClockVFD» &rarr; «Настроить». Устройство появится само.</li>
</ol>
<p class='hint'>На карточке устройства будут:</p>
<ul>
<li>сенсоры погоды с часов (температура, ветер, влажность, давление, облачность)
и диагностика (время работы, RSSI, память);</li>
<li><b>«Сообщение на экран»</b> — введите текст и нажмите «Задать». Символ
<code>|</code> делит сообщение на две строки, без него текст идёт в нижнюю строку;</li>
<li><b>«Время показа сообщения»</b> — сколько секунд держать текст
(<code>0</code> — до нажатия «Очистить экран»);</li>
<li><b>«Показывать сообщения ночью»</b> — иначе в ночном режиме сообщения не видны;</li>
<li><b>«Очистить экран»</b> — убрать сообщение сразу.</li>
</ul>
<p class='hint'>Если устройство не появилось: посмотрите <code>mqttState</code> в /api/status
(<code>auth-error</code> — неверный логин или пароль, <code>error</code>/<code>offline</code> —
адрес или порт брокера), затем в HA откройте MQTT &rarr; «Перезагрузить».
Пароль хранится в /config.json в открытом виде, соединение без TLS — только для домашней сети.</p>
</details>
)HTML";

static const char PAGE_TAIL[] PROGMEM = R"HTML(
</main>
<script>
(function () {
  var i = document.getElementById('ssid'), l = document.getElementById('nets'),
      p = document.getElementById('ssidPick'), s = document.getElementById('ssidScan');
  if (!i || !l || !p || !s) return;
  var got = false;
  function fill(items) {
    l.innerHTML = '';
    items.sort(function (a, b) { return b.rssi - a.rssi; }).forEach(function (t) {
      if (!t.ssid) return;
      var li = document.createElement('li');
      li.innerHTML = '<span class=r>' + t.rssi + ' dBm</span>';
      li.insertBefore(document.createTextNode(t.ssid), li.firstChild);
      li.onclick = function () { i.value = t.ssid; l.hidden = true; };
      l.appendChild(li);
    });
    l.hidden = false;
  }
  function load() {
    fetch('/api/scan').then(function (r) { return r.json(); })
      .then(function (x) { got = true; fill(x); }).catch(function () { l.hidden = true; });
  }
  p.onclick = function () { if (got) l.hidden = !l.hidden; else load(); };
  s.onclick = load;
  document.onclick = function (e) {
    if (e.target !== p && e.target !== s && !l.contains(e.target)) l.hidden = true;
  };
})();

(function () {
  var dash = document.getElementById('dash');
  if (!dash) return;
  function esc(s) {
    return String(s).replace(/[&<>"']/g, function (c) {
      return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c];
    });
  }
  function load() {
    fetch('/api/dash').then(function (r) { return r.json(); }).then(function (items) {
      var html = '';
      items.forEach(function (t) {
        html += "<div class='tile'><div class='k'>" + esc(t.k) + '</div>';
        html += "<div class='v'>" + esc(t.v) + '</div>';
        if (t.s) html += "<div class='s'>" + esc(t.s) + '</div>';
        html += '</div>';
      });
      dash.innerHTML = html;
    }).catch(function () {});
  }
  load();
  setInterval(load, 5000);
})();
</script>
</body>
</html>
)HTML";
