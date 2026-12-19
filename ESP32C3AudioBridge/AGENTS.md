# ESP32-C3 с Python-мостом

[Скетч](ESP32C3AudioBridge.ino) обслуживает встроенную страницу `ui.h`, проксирует HTTP к Python-мосту и предоставляет USB-хранилище. Профили `c3` и `c3-vpn` определены в [корневом platformio.ini](../platformio.ini). Автономный сайт находится в [ESP32Station](../ESP32Station/AGENTS.md).

## Совместимость

- Запускайте `storageTask` до проверки Wi-Fi. Пустой SSID означает режим USB. Ожидание HTTP не должно блокировать чтение `CFG`.
- Согласуйте [storage.h](storage.h), [board_storage.py](../bridge/board_storage.py) и [vault.py](../bridge/services/vault.py). Сохраняйте команды `AUTH`, строки ответов и пределы записи 12 288 байт для настроек и 24 576 для аккаунта. Проверяйте промежуточный файл до подтверждения записи. Не форматируйте LittleFS при обычной загрузке.
- Операция `CFG STATION` относится к сборке с `JARVICE_STATION_USB`. После правок общих заголовков соберите также `c3-station`. При добавлении файлов обновите список копирования в `tests/build_firmware.py`.
- Сохраняйте проверку администратора и `X-SmartBoard` для управляющих запросов, `X-Board-Key` для моста. Не выводите секреты в Serial, ответы или HTML.
- В [network.h](network.h) учитывайте отдельную сборку `JARVICE_WG`. При недоступности VPN исключите прямой запрос в обход туннеля. Различайте отправку Wake-on-LAN и подтверждённое включение ПК.

## Проверки

```sh
.venv/bin/python tests/build_firmware.py c3
.venv/bin/python tests/build_firmware.py c3-vpn
.venv/bin/python -m unittest discover -s tests -p 'test_network.py' -v
.venv/bin/python -m unittest discover -s tests -p 'test_accounts.py' -v
```

[Инструкция для платы](README.md) описывает локальные заголовки. Сборка в CI использует тестовые значения. При работе на стенде отдельно проверьте USB без сети и доступ к `CFG` во время запроса к мосту.
