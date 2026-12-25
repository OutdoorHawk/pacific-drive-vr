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
2. Закрыть игру и запустить `Install-Mod.ps1`.
3. В инжекторе выбрать OpenXR.
4. В настройках игры отключить помощь камеры водителя.

В машине удержание правого стика около секунды сбрасывает центр обзора.

## Версии и откат

`main` – проверенные в игре версии с метками `v*`, `dev` – разработка. Перед каждой установкой профиль копируется в `backups/`.

```
.\Install-Mod.ps1                    # текущие файлы проекта
.\Install-Mod.ps1 -KeepSettings      # то же, но не трогать настройки UEVR
.\Install-Mod.ps1 -Version v0.1.0    # вернуть версию по метке
.\Install-Mod.ps1 -List              # список версий и копий
.\Install-Mod.ps1 -Backup <имя>      # вернуть копию профиля
```

Настройки самой игры (`Set-Graphics.ps1`) и версия UEVR в откат не входят.

## Сборка плагина

`plugin/` – исходники keton/pacific-drive-uevr (коммит 784f953) вместе с историей. Нужны Visual Studio 2022 Build Tools с C++. `Build-Plugin.ps1` собирает DLL и кладёт её в `mod/profile/plugins`.

## Проверка скрипта

Нужен Lua 5.4. Аргументы: чувствительность, знак оси Y, предел поворота камеры, сглаживание.

```
lua mod/tests/simulate.lua 1 -1 120 0
```
