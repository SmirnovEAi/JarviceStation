# GitHub Actions

В [check.yml](check.yml) задания `bridge` и `firmware` запускаются независимо на Linux. Общие ограничения описаны в [родительском файле](../AGENTS.md).

- Для `bridge` используйте Python 3.11, лёгкие зависимости из `tests/requirements.txt` и тесты с подменой внешних клиентов. Не добавляйте зависимость от macOS, звуковых устройств, установленной модели Vosk или USB.
- Для `firmware` сохраняйте независимую проверку `c3`, `c3-vpn`, `c3-station` и `bt-sender` с `fail-fast: false`. Сверяйте версии PlatformIO и названия профилей с [изолированной сборкой](../../tests/build_firmware.py) и обоими файлами `platformio.ini`.
- При добавлении исходника или профиля проверьте, что он попадает в чистую сборку. Не копируйте целиком локальные каталоги с рабочими заголовками. Проверяйте все элементы матрицы, даже если одна цель завершилась ошибкой.

## Локальное воспроизведение

После [подготовки окружения](../../tests/README.md) выполните команды затронутого задания.

```sh
.venv/bin/python -m unittest discover -s tests -v
node --check bridge/dashboard/dashboard.js
node --check bridge/dashboard/audio-worklet.js
for profile in c3 c3-vpn c3-station bt-sender
do
  .venv/bin/python tests/build_firmware.py "$profile" || exit 1
done
```
