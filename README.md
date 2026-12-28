# AirMouse

Управление компьютером рукой и взглядом через обычную камеру, для Windows.

[English below](#english)

## Как поставить

1. Скачайте [архив](https://github.com/Mortemied/AirMouse/archive/refs/heads/main.zip) и распакуйте его целиком.
2. Откройте папку `program` и дважды щёлкните `AirMouse.exe`. Файлы рядом с ним не убирайте.
3. Программа не подписана, поэтому Windows может показать синее окно. Нажмите «Подробнее», затем «Выполнить в любом случае».

Нужны Windows 10 или 11 и любая камера. Все знаки рукой описаны в `program/PROCHTI.txt`.

Дальше новые версии ставит кнопка «Проверить обновление» в настройках программы. Что изменилось, написано в [списке изменений](CHANGELOG.md).

## Что где лежит

| Папка или файл | Что там |
|---|---|
| `program` | готовая программа |
| `src` | исходный код |
| `latest.json` | по нему программа узнаёт о новой версии |
| `tools/publish.py` | проверяет файлы на личные данные и готовит новую версию |

## English

Control your Windows computer with your hand and gaze, using an ordinary camera.

1. Download the [archive](https://github.com/Mortemied/AirMouse/archive/refs/heads/main.zip) and extract all of it.
2. Open the `program` folder and double-click `AirMouse.exe`. Keep the files next to it.
3. The app isn't signed, so Windows may show a blue window. Click "More info", then "Run anyway".

You need Windows 10 or 11 and any camera. All the gestures are described in `program/README.txt`.

After that, the "Check for updates" button in Settings installs new versions. See the [changelog](CHANGELOG.md).
