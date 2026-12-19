# Переносимые алгоритмы станции

Сохраняйте возможность проверять разбор команд, голосовые фразы и форматы данных на компьютере. Ввод-вывод, состояние радио и запись во флеш-память находятся в [src](../src/AGENTS.md). Файл `secrets.example.h` содержит только шаблон.

| Файлы | Что сохранять | Как проверить |
|---|---|---|
| `commands.h` | Граница обращения, кириллица и латиница, приоритет GPT и Code, исходный регистр и текст запроса | [station_routes.cpp](../../tests/station_routes.cpp) |
| `first_voice.h` | Возраст фразы, задержка раннего источника, подавление дублей после подтверждённого обращения, переполнение `millis()` | [test_station.py](../../tests/test_station.py) |
| `accounts.h` | Проверка параметров входа, срока действия и прав. Не расширяйте права по умолчанию | [station_routes.cpp](../../tests/station_routes.cpp) |
| `alice_api.h` | Полный текст запроса, экранирование JSON, разбор ограниченного ответа | [alice_api.cpp](../../tests/alice_api.cpp) в сборке `c3-station` |
| `ble_frames.h` | Фрагменты одного JSON до 1024 байт без LF. После NUL или превышения лимита отклоняйте весь кадр. Сбрасывайте частичный ввод при разрыве | [ble_frames.cpp](../../tests/ble_frames.cpp) |
| `vpn_profile.h`, `vpn_nodes.h`, `vless.h` | Пределы загрузки, строгие форматы, выбор из совместимых узлов, разбор ответа по частям | [vpn_profile.cpp](../../tests/vpn_profile.cpp) |

При изменении формата синхронизируйте потребителя в `src`, ограничения интерфейса и тестовые данные. Для обязательных полей добавляйте случаи с пропуском, неверным типом, значением на границе и выходом за неё. Учитывайте размер в байтах для UTF-8. Не используйте действующие подписки.

```sh
.venv/bin/python -m unittest discover -s tests -p 'test_station*.py' -v
.venv/bin/python -m unittest discover -s tests -p 'test_usb_ble.py' -v
.venv/bin/python -m unittest discover -s tests -p 'test_vpn_profile.py' -v
.venv/bin/python tests/build_firmware.py c3-station
```
