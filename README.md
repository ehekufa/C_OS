# C_OS Linux

C_OS — экспериментальная desktop-система на **Alpine Linux 3.25 для x86_64**. Она загружает стандартное Linux-ядро, собранное как компактный Alpine-пакет `linux-cos`, и запускает графический сеанс **Wayland/Sway**. В образ входят C_OS Launcher и App Center; тяжёлые пользовательские приложения остаются дополнительными пакетами.

Цель проекта — компактный загрузочный ISO размером не более **300 000 000 байт**. Система пока экспериментальная: считать ISO проверенным можно только после успешной сборки, проверки размера и QEMU smoke-теста в CI.

## Что входит в образ

- Alpine Linux x86_64 и компактный профиль ядра с выбранными распространёнными GPU, Ethernet и Wi-Fi драйверами.
- Wayland/Sway, `foot`, `wofi` и `waybar`.
- C_OS Launcher: запуск рабочего стола, настройка проводной сети и запуск штатного `setup-alpine`.
- C_OS App Center: выбор пакетов из Alpine repositories с установкой через `apk`.
- Mesa Gallium, включая программный OpenGL-рендерер llvmpipe; launcher повторяет запуск Sway с Pixman/software-renderer, если автоматический запуск не удался.
- Проводная сеть настраивается через DHCP для `eth0`. Wi-Fi и firmware конкретных устройств устанавливаются отдельно.

В ISO намеренно не включаются браузеры, офисные пакеты, OBS, полный набор firmware и другие крупные приложения. Их можно выбрать позже через App Center; так сохраняется шанс уложиться в лимит. NetSurf легче, но ограниченно поддерживает современные сайты; Falkon компактен как приложение, но приносит крупный QtWebEngine runtime.

Подробнее: [сборка и проверка Linux-образа](docs/alpine-linux.md), [пакеты App Center и их компромиссы](docs/linux-app-runtime.md).

## Статус и проверки

GitHub Actions в `.github/workflows/build-iso.yml` выполняет только Linux-сборку:

1. запускает тесты Linux helper-скриптов;
2. собирает выбранный `linux-cos` kernel flavor с безопасным для CI значением `C_OS_KERNEL_JOBS=1` и `ccache`; при наличии дополнительной памяти число заданий можно увеличить;
3. собирает Alpine ISO и проверяет точный размер, максимум — **300 000 000 байт**;
4. загружает ISO в QEMU, проверяет Linux kernel banner и достижение init-процесса, сохраняет скриншот и serial log;
5. публикует ISO как Actions artifact только после успешной сборки и проверки размера.

Текущий QEMU smoke подтверждает раннюю загрузку Linux до init, но **не подтверждает DHCP, вход в Sway или работу реальной видеокарты**. Тест Launcher проверяет программный fallback на mock-команде Sway; реальная проверка графики и Wi-Fi на физических устройствах всё ещё нужна.

Сборки и артефакты: [GitHub Actions](https://github.com/ehekufa/C_OS/actions/workflows/build-iso.yml). Выбирайте ISO только из запуска, где все шаги Linux job завершились успешно.

## Сборка локально

Нужны `python3`, Git и либо Alpine Linux с root-доступом, либо Docker. Скрипт скачивает Alpine `aports` и использует репозитории Alpine для выбранной версии.

```sh
make alpine-test
make alpine-iso
```

Параметры по умолчанию: `ALPINE_VERSION=3.25`, `ALPINE_BRANCH=3.25-stable`, `ISO_MAX_BYTES=300000000`, `C_OS_KERNEL_JOBS=1`. GitHub Actions сохраняет до 2 GiB `ccache` между сборками и восстанавливает его при изменениях сборочного скрипта; без готового кэша первый запуск дольше.

```sh
make alpine-iso ALPINE_VERSION=3.25 ALPINE_BRANCH=3.25-stable ISO_MAX_BYTES=300000000 C_OS_KERNEL_JOBS=1
```

При сборке через Docker ISO появляется в `build/alpine-c-os-3.25/out/c_os-alpine.iso`. Для локального QEMU smoke-теста нужны `qemu-system-x86_64` и доступный VNC display:

```sh
python3 tools/alpine/qemu_smoke.py \
  --iso build/alpine-c-os-3.25/out/c_os-alpine.iso \
  --output-dir build/alpine-c-os-3.25/qemu-smoke \
  --seconds 20
```

Сборка выполняется как root внутри Alpine build environment. Для безопасного первого запуска используйте виртуальную машину. Пункт Launcher `Install Alpine Linux to a disk` запускает `setup-alpine`, который может изменить выбранный диск.

## Каталог приложений

App Center устанавливает выбранные пакеты непосредственно через `apk`; по умолчанию они не добавляются в ISO.

| Назначение | Лёгкий вариант | Другие варианты |
|---|---|---|
| Веб | NetSurf — компактный, с ограничениями на современных сайтах | Falkon, Firefox |
| Почта | aerc (терминал) | Thunderbird |
| Чаты | Profanity (XMPP), Irssi (IRC) | Dino, Nheko, Mumble, WeeChat |
| Видео | mpv, wf-recorder | OBS Studio |
| Графика | Mesa Gallium и llvmpipe | Vulkan ICD и firmware по выбору |

Доступность и размер зависят от Alpine repositories и выбранного оборудования. Не добавляйте все варианты в boot image до измерения полного ISO.

## Структура репозитория

- `tools/alpine/` — профиль mkimage, сборка, Launcher, App Center, настройка kernel config и QEMU smoke.
- `tests/test_alpine_*.py` — тесты меню приложений, fallback Sway, конфигурации ядра и публикации логов.
- `docs/` — инструкции по Alpine-сборке и каталогу приложений.
- `website/` — статическая страница проекта, проверяемая отдельным GitHub Actions workflow.
