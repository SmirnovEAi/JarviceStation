# Внешние сервисы

Токены и названия устройств задаются в настройках администратора или переменными процесса. Переменные процесса имеют приоритет. Значения PC_KEY, PC_URL, HA_URL и OPENAI_VPN_PROXY задаются только на хосте. Секреты не помещайте в URL или в тела настраиваемых действий.

## Дом и ТВ

- **yandex_home.py** использует [Яндекс Дом](https://yandex.ru/dev/dialogs/smart-home/doc/ru/concepts/platform-protocol) с SMARTBOARD_YANDEX_HOME_TOKEN. Разрешения iot:view и iot:control дают чтение и управление соответственно. Для получения идентификаторов запустите из корня `python bridge/server.py --check-yandex home` с тем же окружением. Команда «Джарвис, проверь умный дом» показывает число устройств. Запрос изменения считается успешным только при DONE для каждого действия.
- **tv.py** принимает «Джарвис, Яндекс ТВ громче» и «Джарвис, Сбер ТВ выключи». Операции после ТВ — включи, выключи, громче, тише, без звука, верни звук. Яндекс ТВ должен отображаться в Яндекс Доме, укажите YANDEX_TV_ID. Поддержка проверяется через возможности устройства.
- Для Сбер ТВ нужен уже сопряжённый [media_player Home Assistant](https://www.home-assistant.io/integrations/media_player/). Задайте HA_URL вида https://ha.example.org:8123, HA_TOKEN и SBER_TV_ENTITY вида media_player.living_room. Клиент проверяет состояние и вызывает [сервис REST](https://developers.home-assistant.io/docs/api/rest/). Поддержка зависит от модели, сети и интеграции, в частности из выключенного состояния. Это адаптер HA, универсальное прямое управление Салют ТВ по IP не реализовано. Ответ HA подтверждает приём запроса.

## Музыка

- **yandex_music.py** отвечает за поиск, проверку неофициального клиента и адрес трека. Авторизация и очередь описаны в корневом README.
- **media.py** поддерживает «Джарвис, YouTube Music Кино Группа крови». По умолчанию работает [неофициальный ytmusicapi](https://ytmusicapi.readthedocs.io/en/stable/reference/search.html) без пользовательской сессии, фильтр songs. При YOUTUBE_API_KEY используется [официальный YouTube Data API](https://developers.google.com/youtube/data/reference/rest/v3/search/list) с категорией Music. В обоих случаях откройте ссылку из результата. Автовоспроизведения и скачивания аудио нет. Каталоги могут различаться.
- «Джарвис, Spotify Queen» возвращает ссылку. «Джарвис, включи Spotify Queen» запрашивает [воспроизведение](https://developer.spotify.com/personal/documentation/web-api/reference/start-a-users-playback) на активном Spotify Connect. Нужен Premium и user-modify-playback-state. Укажите SPOTIFY_ACCESS_TOKEN или пару SPOTIFY_CLIENT_ID и SPOTIFY_REFRESH_TOKEN от вашего [публичного PKCE-клиента](https://developer.spotify.com/personal/documentation/web-api/concepts/authorization-code-pkce-flow). Первичный вход для Spotify внешний. Повторные запросы используют кэш. Замена refresh token хранится в памяти процесса. Если исходный токен истёк или стал недействительным после перезапуска, заново авторизуйте PKCE-клиент.

## Модели

**chatgpt.py** реализует [вход открытого приложения](https://developers.openai.com/siwc/token-sharing-open-source/sign-in) и [Responses API](https://developers.openai.com/siwc/token-sharing-open-source/models-and-inference). Один профиль на плату. На ПК моста откройте панель по HTTP с числовым адресом 127.0.0.1, войдите как admin, нажмите Continue with ChatGPT. Разрешите плану выполнять запросы. Доступ зависит от аккаунта и предоставленных разрешений. Согласие на идентификацию само по себе недостаточно.

Проверяются state, PKCE S256, подпись ID-токена, issuer, audience, срок, nonce и прежний subject. Учетные данные хранятся через [Vault](../services/README.md). Для выхода используйте кнопку в настройках. Мост пытается отозвать refresh token и удаляет токены из активной записи. Привязка клиента остаётся для повторного входа. При ошибке отзыва отключите приложение в ChatGPT.

«ДжарвисGPT объясни код» отправляет один текстовый запрос с store=false и stream=true. Без OPENAI_MODEL используется первый видимый slug из каталога аккаунта. При запуске без --chatgpt-board модуль **models.py** поддерживает [отдельный API-ключ](https://developers.openai.com/api/docs/quickstart) и обязательный OPENAI_MODEL. Для Claude используются ANTHROPIC_API_KEY и ANTHROPIC_MODEL. Текст ответа выводится в панели, не исполняется и не добавляется в команды.

**remote.py** подписывает команды к [агенту ПК](../services/README.md) и поддерживает отправку Wake-on-LAN с моста.
