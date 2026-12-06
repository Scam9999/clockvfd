# ClockVFD

Прошивка часов на VFD-дисплее Nixdorf BA63 (20×2) для ESP8266.

- часы и дата по NTP, часовой пояс настраивается;
- ночной режим (по умолчанию 22:00–08:00, только время);
- погода Open-Meteo: температура, ветер, влажность, давление, облачность;
- веб-интерфейс настройки Wi-Fi и параметров;
- AP-fallback `ClockVFD-XXXX` при отсутствии Wi-Fi;
- OTA: веб-страница `/update` и ArduinoOTA;
- настройки в `/config.json` на LittleFS, переживают OTA.

## Быстрый старт

Нужны только VS Code с расширением **PlatformIO IDE**, USB-кабель и интернет.
Платформу ESP8266 и библиотеки из `lib_deps` PlatformIO скачает сам при первой сборке —
отдельно устанавливать зависимости не нужно, но без интернета первая сборка не пройдёт.

1. Откройте папку проекта в VS Code.
2. Если железо отличается от типового — поправьте `src/hardware/BoardConfig.h`
   (пин, скорость, инверсия) и, при необходимости, `board` в `platformio.ini`.
3. Соберите и прошейте по USB:

   ```bash
   pio run -e clockvfd -t upload
   ```

   Если у платы нет auto-reset, перед командой переведите её в bootloader
   (зажать FLASH → RESET → отпустить FLASH) — подробности в разделе
   «Первая прошивка по USB».

   Если команда `pio` не найдена в терминале — собирайте кнопками в панели PlatformIO
   VS Code (**Build**, **Upload**) или через терминал **PlatformIO Core CLI**.
   При желании можно заранее скачать платформу и библиотеки: `pio pkg install`.

4. После загрузки подключитесь к открытой сети **`ClockVFD-XXXX`**, откройте
   `http://192.168.4.1/` и введите имя/пароль своей Wi-Fi. Дальше — только OTA.

| Что чаще всего меняют | Где | По умолчанию |
|---|---|---|
| Пин TX дисплея | `BoardConfig.h` → `VFD_TX_PIN` | `4` (D2) |
| Скорость и инверсия | `VFD_BAUD`, `VFD_INVERTED` | `9600`, `true` |
| Плата и разметка flash | `platformio.ini` → `board`, `board_build.ldscript` | `esp12e`, 4 МБ (1 МБ LittleFS) |

Подробности — в разделах ниже: «Адаптация под своё железо» и «Первая прошивка по USB».

## Железо

| Что | Значение по умолчанию |
|---|---|
| MCU | ESP8266 (ESP8266MOD / ESP-12E/F), 4 МБ flash |
| Дисплей | Nixdorf BA63, 20×2, CP866 |
| Питание дисплея | 12 В (отдельный источник, GND общий) |
| Линия данных | TX → **GPIO4 (D2)**, 9600 бод, инвертированная логика |

Подключение как в старом рабочем проекте: TX ESP8266 → RX дисплея, GND общий, питание дисплея 12 В. Если дисплей не отвечает, смотрите README библиотеки `NixdorfVFD` (там описано, как обойти/перепаять RS-232 драйвер).

## Адаптация под своё железо

### Пин, скорость, инверсия

Всё в одном файле: **`src/hardware/BoardConfig.h`**.

```cpp
#define VFD_TX_PIN   4     // GPIO, не номер Arduino (D2 = 4)
#define VFD_BAUD     9600
#define VFD_INVERTED true
```

Можно не менять файл, а переопределить в `platformio.ini`:

```ini
build_flags =
    -D CLOCKVFD_DEBUG=1
    -D VFD_TX_PIN=4
    -D VFD_BAUD=9600
    -D VFD_INVERTED=true
```

Если экран пустой/мусор:

- проверьте питание 12 В и общий GND;
- попробуйте `VFD_INVERTED=false` (если драйвер RS-232 обойдён);
- проверьте, что выбран правильный GPIO;
- убедитесь, что пин не занят (не используйте GPIO0/2/15/16 без необходимости).

### Плата и flash

По умолчанию:

```ini
board = esp12e
```

Подходят также `nodemcuv2`, `d1_mini` (4 МБ). Для 4 МБ используется разметка
`eagle.flash.4m1m.ld` (1 МБ LittleFS).

Другой объём flash:

```ini
; 2 МБ
board_build.ldscript = eagle.flash.2m512.ld

; 1 МБ (OTA может не поместиться — проверьте размер прошивки)
board_build.ldscript = eagle.flash.1m64.ld
```

Проверить реальный размер flash:

```bash
esptool --port COMx --before default-reset flash-id
```

Если плата не имеет auto-reset (как у автора), в `platformio.ini` стоит:

```ini
board_upload.resetmethod = ck
```

Для плат с auto-reset можно заменить на `nodemcu`.

### Другой дисплей

Библиотека `NixdorfVFD` рассчитана на BA63, 20 колонок × 2 строки.
Для дисплея с другой геометрией/протоколом нужен отдельный драйвер;
`VFD_COLUMNS` меняет только обрезку/дополнение строк, но не протокол.

### ESP32

Текущая прошивка — **только ESP8266** (ESP8266WiFi, ESP8266WebServer,
ArduinoOTA для ESP8266). Для ESP32 нужен отдельный порт сетевого слоя
и замена SoftwareSerial на HardwareSerial.

## Первая прошивка по USB

Если на плате нет auto-reset:

1. Зажмите **FLASH**, нажмите и отпустите **RESET**, отпустите **FLASH**.
2. Прошейте:
   ```bash
   pio run -e clockvfd -t upload --upload-port COMx
   ```
   Если встроенный в PlatformIO esptool падает на загрузке stub
   (`Invalid head of packet`), используйте глобальный esptool:
   ```bash
   esptool --chip esp8266 --port COMx --baud 115200 \
     --before no-reset --after soft-reset write-flash 0x0 \
     .pio/build/clockvfd/firmware.bin
   ```
3. После `soft-reset` плата загрузится в обычном режиме.

Дальше USB не нужен — обновляйтесь по OTA.

## OTA

- Через браузер: `http://<IP>/update`, выбрать `firmware.bin`.
- Через PlatformIO:
  ```bash
  pio run -e clockvfd_ota -t upload --upload-port <IP>
  ```
- ArduinoOTA: hostname `ClockVFD` (или ваш), порт 8266.
- mDNS: `http://ClockVFD.local/`, если сеть умеет mDNS.

Пароля на OTA и настройки сейчас нет — не открывайте устройство в интернет.

## Веб-интерфейс и API

| Метод | Путь | Назначение |
|---|---|---|
| GET | `/` | страница настроек |
| POST | `/save` | сохранить настройки: Wi-Fi/имя — с перезагрузкой, остальное сразу |
| POST | `/reset` | сбросить настройки |
| GET | `/api/status` | JSON: IP, RSSI, uptime, время, погода, heap, причина последней перезагрузки |
| GET | `/api/dash` | JSON для плиток дашборда на главной странице (обновляется каждые 5 с) |
| GET | `/api/scan` | список Wi-Fi сетей |
| POST | `/api/message` | показать сообщение на экране: `text`, `ttl`, `layout`, `prio` |
| POST | `/api/message/clear` | убрать сообщение |
| GET/POST | `/update` | OTA |

Настройки: Wi-Fi, часовой пояс, ночной режим, имя устройства,
включение погоды и координаты. Имя сети Wi-Fi вводится вручную в поле **«Сеть»**;
стрелка **▾** рядом открывает список найденных сетей с уровнем сигнала, кнопка **⟳**
пересканирует эфир. Сканирование идёт только по нажатию — открытие страницы часы не подвешивает.

На главной странице сверху — **мини-дашборд**: время и дата, температура, ветер,
влажность, давление (мм рт. ст. и гПа), облачность, когда обновлялась погода и сколько
длился запрос, Wi-Fi, память и фрагментация, аптайм с версией, состояние Home Assistant
с адресом брокера, активное сообщение, имя устройства, топик MQTT и причина последней
перезагрузки. Плитки обновляются сами каждые 5 секунд (`/api/dash`), страница не
перезагружается.

`POST /save` применяет **без перезагрузки** часовой пояс, ночной режим, включение погоды и
координаты (после смены координат погода запрашивается сразу). Перезагрузка остаётся только
для Wi-Fi (SSID/пароль) и имени устройства — они фиксируются при старте (`WiFi.begin`, mDNS,
`ArduinoOTA`). Кнопка «Сохранить» сообщает, что было применено.

## Погода

- Источник: **Open-Meteo**, API-ключ не нужен, HTTP (без TLS).
- Обновление раз в 10 минут; при ошибке — повтор с backoff до 10 минут.
- Запрос **асинхронный** (`ESPAsyncTCP` + `asyncHTTPrequest`): часы и веб-интерфейс
  не блокируются, пока идёт обмен. Таймаут приёма — 8 с, страховочный дедлайн — 12 с.
- Во время OTA (`/update` или ArduinoOTA) новый запрос не начинается.
- Вторая строка показывает 5 значений по кругу каждые 5 секунд:
  температура, ветер, влажность, давление, облачность.
- Ночью (по настройке) погода не показывается — только время.
- Чтобы проверить погоду ночью, поставьте начало и конец ночного режима
  одинаковыми (например, 0 и 0) — режим выключится.
- `/api/status` содержит `weatherValid`, `weatherAge`, `weatherError`,
  `weatherState` (`idle`/`fetching`/`ok`/`error`/`disabled`), `weatherFetchMs`
  и текущие значения.

## Home Assistant (MQTT Discovery)

Часы сами появляются в HA: при подключении публикуют retained-конфиги в
`homeassistant/<тип>/clockvfd_XXXX_<сущность>/config`. Править `configuration.yaml` не нужно.
Проверено с дополнением **Mosquitto broker** в Home Assistant.

Что нужно:

1. В HA установлен **Mosquitto broker** (или другой брокер). Если брокер требует
   авторизацию — создайте пользователя для часов:
   Настройки → Люди → Пользователи → Добавить пользователя (например `clockvfd`).
   При анонимном доступе пользователь не нужен, поля логина и пароля оставьте пустыми.
2. На странице часов заполнить блок **Home Assistant**: адрес брокера (IP HA), порт `1883`,
   пользователь, пароль, базовый топик `clockvfd`, галочка «Отдавать данные в MQTT».
   Сохранение применяется сразу, без перезагрузки. Под полями есть раскрывающаяся подсказка
   **«Как пользоваться вместе с Home Assistant»** — те же шаги, что ниже, всегда под рукой.
3. `/api/status` → `mqttState: "connected"`, счётчик `mqttPublished` растёт.
4. В HA: Настройки → Устройства и службы → MQTT → «Обнаружено: ClockVFD» → Настроить.

### Как пользоваться без правки конфигов

Всё делается мышкой на карточке устройства **ClockVFD** в HA:

1. **«Сообщение на экран»** (сущность типа «Текст») — введите текст и нажмите «Задать».
   Если в тексте есть `|` или перевод строки, сообщение займёт **обе** строки, иначе — только
   нижнюю (часы сверху остаются). Пример: `Стирка готова|Развесь бельё`.
2. **«Время показа сообщения»** (число, секунды) — сколько держать текст: `60` по умолчанию,
   `0` — до нажатия «Очистить экран».
3. **«Показывать сообщения ночью»** (переключатель) — выключен: ночью сообщения не показываются.
4. **«Очистить экран»** (кнопка) — убрать сообщение сразу.

Время и ночной режим применяются к следующим сообщениям, менять их можно в любом порядке.
Идентификаторы сущностей HA генерирует сам (например `number.clockvfd_vremya_pokaza_soobshcheniya`),
поэтому проще ориентироваться на названия на карточке устройства.

Сущности (устройство `ClockVFD`, идентификатор `clockvfd_<mac>`):

| Сущность | Что это |
|---|---|
| `sensor.clockvfd_temperature`, `_humidity`, `_pressure`, `_wind_speed`, `_wind_direction`, `_cloud_cover` | погода с часов |
| `sensor.clockvfd_weather_state` | `idle` / `fetching` / `ok` / `error` / `disabled` |
| `sensor.clockvfd_uptime`, `_rssi`, `_heap`, `_boot_count`, `_reset_reason`, `_disconnects` | диагностика |
| `text.clockvfd_display` («Сообщение на экран») | текст на экран часов |
| `button.clockvfd_clear` («Очистить экран») | убрать сообщение |
| `number` («Время показа сообщения») | TTL сообщений, секунды |
| `switch` («Показывать сообщения ночью») | показывать сообщения в ночном режиме |
| `binary_sensor.clockvfd_online` | `offline` по LWT, если часы пропали |

Топики:

| Топик | Направление | Формат |
|---|---|---|
| `clockvfd/state` | часы → HA | JSON: `temp`, `humidity`, `pressure`, `wind_speed`, `wind_deg`, `cloud`, `weather`, `uptime`, `rssi`, `heap`, `boot_count`, `reset_reason`, `disconnects`, `ip`, `time` |
| `clockvfd/status` | часы → HA | `online` / `offline` (retained, LWT) |
| `clockvfd/display/set` | HA → часы | текст; `|` или перевод строки делит на две строки |
| `clockvfd/display/json` | HA → часы | `{"text":"…","ttl":300,"prio":1,"layout":"full"}` |
| `clockvfd/display/state` | часы → HA | что сейчас на экране |
| `clockvfd/clear` | HA → часы | очистить сообщение |
| `clockvfd/config/ttl` | HA → часы | команда: время показа по умолчанию, секунды |
| `clockvfd/config/ttl/state` | часы → HA | фактический TTL (retained) |
| `clockvfd/config/prio` | HA → часы | команда: `1` — показывать ночью, `0` — нет |
| `clockvfd/config/prio/state` | часы → HA | фактический ночной режим (retained) |

Command- и state-топики разделены намеренно: если публиковать состояние в топик,
на который устройство подписано, брокер возвращает ему его же сообщение и получается
бесконечный цикл «принял значение → опубликовал заново».

Путь через `display/json` (`layout`, `ttl`, `prio`) остаётся для автоматизаций, но для ручного
управления он не нужен: `layout` определяется по `|`, а `ttl`/`prio` берутся из сущностей выше.
`layout`: `full` — обе строки, `bottom` — только нижняя. `prio: 1` — показывать и ночью.
`ttl` в секундах, `0` — до отмены. Текст длиннее 20 символов показывается бегущей строкой.

Уведомление из автоматизации:

```yaml
automation:
  - alias: "Стирка закончилась → на часы"
    trigger:
      - platform: state
        entity_id: sensor.washer_state
        to: "finished"
    action:
      - service: mqtt.publish
        data:
          topic: clockvfd/display/json
          payload: '{"text":"Стирка готова|Развесь бельё","ttl":120,"prio":1,"layout":"full"}'
```

Постоянное показание (обновляется раз в минуту, нижняя строка):

```yaml
automation:
  - alias: "ClockVFD: температура в спальне"
    trigger:
      - platform: time_pattern
        minutes: "/1"
    action:
      - service: mqtt.publish
        data:
          topic: clockvfd/display/json
          payload: '{"text":"Спальня {{ states(''sensor.bedroom_temperature'') }} C","ttl":300,"layout":"bottom"}'
```

Без MQTT то же самое можно отправить по HTTP:

```bash
curl -X POST http://<IP>/api/message -d 'text=Стирка готова|Развесь бельё&ttl=120&prio=1'
```

## Структура проекта

```
src/
├── main.cpp
├── hardware/BoardConfig.h     // пины, скорость, инверсия
├── config/Settings.*          // настройки в LittleFS/JSON
├── display/Display.*          // VFD 20×2
├── net/WifiService.*          // STA + AP-fallback + captive DNS
├── net/WebService.*           // страницы, API, HTTP OTA
├── net/OtaService.*           // ArduinoOTA + прогресс на VFD
├── net/MqttService.*          // MQTT + Home Assistant Discovery
├── services/TimeService.*     // NTP + TZ
├── services/WeatherService.*  // Open-Meteo, асинхронный запрос
├── services/MessageService.*  // сообщения на экран (TTL, приоритет, бегущая строка)
├── ui/Page.h                  // HTML в PROGMEM
└── util/Timer.h               // таймер на millis()
lib/NixdorfVFD/                // MIT, фиксированная версия
```

Внешние библиотеки (`lib_deps` в `platformio.ini`): ArduinoJson 7,
ESPAsyncTCP + asyncHTTPrequest (асинхронный HTTP-клиент погоды),
PubSubClient (MQTT), NixdorfVFD (vendored).
Перед первой сборкой на новой машине: `pio pkg install`.

## Диагностика

| Симптом | Что проверить |
|---|---|
| Нет AP `ClockVFD-XXXX` | RESET/питание; лог COM4 на 115200; LittleFS форматируется при первом старте |
| VFD пустой или мусор | 12 В, общий GND, `VFD_TX_PIN`, `VFD_INVERTED`, `VFD_BAUD`, RS-232 драйвер дисплея |
| «Кракозябры» после включения | VFD не успел стартовать; в 0.2.3+ четыре попытки CP866 за ~2 с. Если повторяется — увеличьте задержки в `Display::begin()` или проверьте питание 12 В |
| USB-прошивка не идёт | Ручной bootloader (FLASH+RESET), глобальный esptool 5.x, скорость 115200, драйвер CP210x |
| OTA не находится | Устройство и ПК в одной сети, IP верный, firewall, `/api/status` |
| Погода `weatherValid=false` | Интернет/DNS, `weatherError`/`weatherState` в `/api/status`, доступность `api.open-meteo.com` по HTTP |
| `mqttState=auth-error` | Неверные пользователь/пароль MQTT (в HA: Настройки → Люди → Пользователи) |
| `mqttState=error`/`offline` | Адрес/порт брокера, доступность с ESP (ping с ПК), firewall, `mqttHost` — лучше IP, а не имя |
| Устройство часто мигает `unavailable` в HA | Смотрите `sensor.clockvfd_disconnects` и `_boot_count`: растёт только `disconnects` — рвётся Wi-Fi/сессия брокера (с 0.4.6 keepalive 60 с); растёт и `boot_count` — плата перезагружается, причина в `reset_reason`. В COM-логе (115200) при обрыве пишется `[mqtt] connection lost (<код>: <причина>)` |
| Сообщение или настройка «повторяются» в журнале HA | Это восстановление последнего состояния HA после `unavailable`→`available`, а не повторная отправка; на дисплее повторов нет — сверяйтесь с ростом `disconnects` |
| Устройство не появилось в HA | MQTT-интеграция включена в HA; после смены базового топика удалите устройство и подождите ~минуту (конфиги публикуются заново при переподключении) |
| Сообщение не появляется на экране | Ночной режим (нужен `prio=1`), `messageActive` в `/api/status`, подписка на `clockvfd/display/set` |
| Устройство само перезагружается | `resetReason`/`resetInfo` в `/api/status`: `Exception`, `Software Watchdog`, `Power on` |
| Неверное время | Часовой пояс в настройках (POSIX TZ, например `YEKT-5`) |
| Настройки пропали | LittleFS мог быть отформатирован; введите заново |

## Безопасность

Веб-интерфейс, OTA и AP сейчас без пароля. Это допустимо только в доверенной
домашней сети. Не публикуйте устройство в интернет; при необходимости
добавьте Basic Auth на `/`, `/save`, `/reset`, `/update` и пароль на AP.

## Благодарности

- [NixdorfVFD](https://github.com/MrTransistorsChannel/NixdorfVFD) — MIT,
  драйвер BA63 и конверсия UTF-8 → CP866.
- [Open-Meteo](https://open-meteo.com/) — погода без API-ключа.

