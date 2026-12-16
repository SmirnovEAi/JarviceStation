# Прошивка ESP32-C3

Эта папка дополняет [вариант ESP8266](../NodeMCUAudioBridge/README.md). Профили PlatformIO используют esp32-c3-devkitm-1 как совместимую цель C3 со встроенным USB. Проверяйте размер flash и распиновку своего модуля.

1. Скопируйте secrets.example.h в secrets.h. Заполните SSID и пароль сети 2,4 ГГц, BRIDGE_URL со схемой http и портом без завершающего слеша, отдельные BOARD_KEY (20 и более печатных ASCII без пробелов) и ADMIN_PASSWORD (12 и более символов). BOARD_KEY должен совпадать с SMARTBOARD_KEY. Не добавляйте secrets.h и vpn.h в Git.
2. Для Wake-on-LAN раскомментируйте PC_WOL_MAC и впишите шесть байтов MAC сетевой карты ПК. Для VPN см. [конвертер](../tools/README.md).
3. Из корня репозитория запустите сборку, предварительно установив PlatformIO в виртуальное окружение.

```sh
.venv/bin/python -m pip install platformio==6.1.19
.venv/bin/python -m platformio run -e c3
```

Вариант c3-vpn дополнительно собирает WireGuard-ESP32. При работе через Arduino IDE используйте ESP32C3 Dev Module, USB CDC On Boot Enabled, разделы с SPIFFS для LittleFS. Для воспроизводимости ориентируйтесь на Arduino-ESP32 2.0.17 из PlatformIO. Для VPN в IDE нужны WireGuard-ESP32 0.1.5, JARVICE_WG и vpn.h. Более новые версии ядра отдельно не проверены.

4. Сохраните копию исходной flash и остановите программы, занимающие порт. Сверьте порт в системе. Следующая команда **перезаписывает прошивку**. Подставьте профиль и устройство.

```sh
.venv/bin/python -m platformio run -e c3 -t upload --upload-port /dev/cu.usbmodem1101
```

5. На скорости 115200 проверьте сообщение SmartBoard с IP. Закройте монитор перед запуском [моста](../bridge/README.md). Для проверки введите на странице платы «Джарвис, проверка связи». Пароль страницы локальный, логин admin. Не публикуйте HTTP-страницу в интернет.

| Файл | Задача |
|---|---|
| ESP32C3AudioBridge.ino | Инициализация, авторизация, веб-сервер, пересылка на мост и POST /wake |
| ui.h | Страница C3 для текстовых команд, ссылок, звука и пробуждения ПК |
| network.h | Wi-Fi, NTP, настройка WireGuard и UDP Wake-on-LAN |
| storage.h | Отдельная задача USB и проверка ключа, CFG GET/PUT/STAGED/COMMIT/INIT/INFO/WAKE, отдельные AUTHGET/AUTHPUT/AUTHSTAGED/AUTHCOMMIT |
| secrets.example.h, vpn.example.h | Шаблоны параметров, подставляемых при сборке |

Конфигурация ограничена 12 КиБ, OAuth — 24 КиБ в зашифрованном Base64. Запись проходит через промежуточный файл. При USB-хранении используйте для настроек панель моста. Токены ChatGPT не передаются по HTTP на плату. Микрофон подключён к браузеру на ПК или телефоне, местный I²S пока не используется.
