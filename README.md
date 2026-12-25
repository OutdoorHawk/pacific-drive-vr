# Pacific Drive VR

Доработки VR-режима Pacific Drive поверх [UEVR](https://github.com/praydog/UEVR) 1.05 и профиля [keton/pacific-drive-uevr](https://github.com/keton/pacific-drive-uevr) v0.4.2.

## Что внутри

- `mod/scripts/car_head_aim.lua` – прицеливание головой в машине (режим прицела HMD).
- `mod/profile/` – рабочие настройки профиля UEVR. Основаны на профиле keton, лицензия MIT приложена.
- `mod/tests/simulate.lua` – проверка скрипта на имитации, без игры.
- `Start-VR.cmd` – ждёт шлем, запускает игру и подключает UEVR.
- `Set-Runtime.ps1` – переключает UEVR между OpenXR и OpenVR. Путь к настройкам инжектора привязан к этому ПК.
- `Set-Graphics.ps1` – настройки графики игры и рендера UEVR под VR. Рассчитаны на 100% разрешения игры в SteamVR.
- `mod/scripts/perf_log.lua` и `Measure-Perf.ps1` – замер FPS, видеокарты и потоков игры. Запустить `Measure-Perf.ps1` до игры, сводка появится после выхода.

## Установка

1. Распаковать UEVR 1.05 в папку `UEVR` в корне проекта.
2. Импортировать профиль keton v0.4.2 в UEVR.
3. Скопировать содержимое `mod/profile` и папку `mod/scripts` в `%APPDATA%\UnrealVRMod\PenDriverPro-Win64-Shipping`.
4. В инжекторе выбрать OpenXR.
5. В настройках игры отключить помощь камеры водителя.

В машине удержание правого стика около секунды сбрасывает центр обзора.

## Проверка скрипта

Нужен Lua 5.4. Аргументы: чувствительность, знак оси Y, предел поворота камеры, сглаживание.

```
lua mod/tests/simulate.lua 1 -1 120 0
```
