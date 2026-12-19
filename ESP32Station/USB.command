#!/bin/zsh
set -eu
cd "$(dirname "$0")"
if ! /bin/launchctl list local.jarvicestation.usb >/dev/null 2>&1; then
  /bin/launchctl submit -l local.jarvicestation.usb -- "$PWD/../.venv/bin/python" "$PWD/usb_panel.py"
fi
if [[ -f "$PWD/../.jarvice/audio-node.json" ]] && ! /bin/launchctl list local.jarvicestation.audio >/dev/null 2>&1; then
  /bin/launchctl submit -l local.jarvicestation.audio -- "$PWD/../.venv/bin/python" "$PWD/clients/audio_node.py" "$PWD/../.jarvice/audio-node.json"
fi
for attempt in {1..25}; do
  if [[ "$(/usr/bin/curl --noproxy '*' -s -o /dev/null -w '%{http_code}' --max-time 1 http://127.0.0.1:8787/)" == 401 ]]; then
    /usr/bin/open 'http://127.0.0.1:8787/#wifi'
    exit 0
  fi
  sleep .2
done
echo 'Панель не запустилась. Проверьте доступ к проекту, привязку платы и порт 8787.'
exit 1
