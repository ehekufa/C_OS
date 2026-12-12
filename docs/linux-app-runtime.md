# C_OS на базе Alpine Linux

## Целевой дизайн

C_OS должна загружать **настоящее Linux-ядро непосредственно на машине**. Linux не является VM-гостем и не отдельным пунктом меню bare-metal C_OS. Целевая платформа — Alpine Linux x86_64, Wayland/Sway; C_OS Launcher и App Center запускаются в пользовательском окружении Alpine.

Приложения устанавливаются из Alpine repositories через `apk`, а не только сохраняются как выбранный список. App Center использует категории и чекбоксы. Приоритет каталога — OBS Studio и мессенджеры; игры не добавляются в исходный набор.

## Реализованная заготовка

В дереве добавлены:

- `tools/alpine/mkimg.zz_c_os.sh` — профиль Alpine `c_os` для `mkimage.sh`; он создаёт x86_64 ISO с компактным flavor `cos`, Sway/Mesa boot repository и Alpine bootloader. Flavor собирается из Alpine `virt` kernel config с добавленными распространёнными Intel/AMD/Nouveau GPU, Ethernet и Wi-Fi модулями.
- `tools/alpine/prepare-kernel-config.py` — формирует flavor `cos` из конфигов текущей ветки Alpine перед сборкой локального `linux-cos` APK из upstream kernel recipe.
- `tools/alpine/build-image.sh` и Make target `make alpine-iso` — сборка на Alpine build host или через Docker. Текущий кандидат: `ALPINE_VERSION=3.25`, `ALPINE_BRANCH=3.25-stable`; обе переменные переопределяются. Сборка обновляет выбранные `main`/`community` mirrors и запускает `apk add --simulate` для приложений, Mesa, Vulkan и firmware из App Center. В Actions Alpine 3.24 preflight остановился на `telegram-desktop` из-за отсутствующего `so:libada.so.3`. После удаления Telegram, Alpine 3.25 preflight успешно разрешил выбранный каталог (simulation: 412 packages), включая четыре messenger choices. Первый полный build создал ISO размером **515 899 392 bytes** при лимите 300 000 000; kernel modloop один занимал 320 061.44 KiB (312.56 MiB). В профиле уже выбирался `linux-firmware-none`, поэтому основной избыток — полный набор модулей `linux-lts`, а не только firmware. Wrapper сохраняет `linux-firmware-none`, не позволяя `update-kernel` добавлять полный firmware meta-package; дополнительно сборка теперь создаёт собственный компактный пакет `linux-cos` из Alpine `virt` baseline с распространёнными GPU, Ethernet и Wi-Fi драйверами. Новый размер и boot-smoke после этого изменения ещё не подтверждены.
- `tools/alpine/genapkovl-cos.sh` — начальный overlay: hostname, Alpine repositories, wired DHCP через OpenRC, Sway-конфигурация, launcher и App Center.
- `tools/alpine/c-os-launcher` — текстовый first-run launcher: настройка сети, установка Sway, создание пользовательского desktop account с задаваемым паролем и запуск `setup-alpine`. Sway стартует с `WLR_NO_HARDWARE_CURSORS=1`; при неудаче обычного запуска есть retry с `WLR_RENDERER=pixman`, `LIBGL_ALWAYS_SOFTWARE=1` и `MESA_GL_VERSION_OVERRIDE=3.3`.
- `tools/alpine/c-os-app-center` — категории/checkboxes и реальные вызовы `apk update` / `apk add`. Добавлены лёгкие альтернативы: NetSurf для минимального браузинга (современные сайты поддерживаются ограниченно), aerc для почты в терминале, Profanity/Irssi для чатов, mpv и wf-recorder вместо полного OBS-набора. По запросу добавлен Falkon; его интерфейс компактный, но QtWebEngine runtime всё ещё крупный. Полные варианты Firefox, Thunderbird и OBS оставлены опциональными; игр нет.

Legacy `make iso` пока не переименована: она по-прежнему создаёт прежний freestanding C_OS образ. В `.github/workflows/build-iso.yml` добавлен отдельный job `build-alpine-iso`: GitHub Actions работает на Ubuntu host, проверяет Docker, собирает образ внутри Alpine 3.25 Docker container, повторно проверяет и публикует фактический размер, затем запускает QEMU на 20 секунд. Скриншот и `serial.log` публикуются отдельным artifact. Это nested Docker build, а не `container:` для всего job: hosted runner остаётся доступен для GitHub Actions и QEMU, а сама сборка проходит в Alpine. Конфигурация workflow сама по себе не подтверждает сборку, размер ISO или boot-smoke: проверяйте результаты конкретного запуска и его artifacts. `make alpine-iso` — отдельная цель на время миграции, а не подтверждение, что legacy default boot path уже заменён. Это различие нужно сохранять до успешной проверки Alpine ISO и решения о переводе default build/release artifacts.

## Пакеты, размер и графика

Полный ISO ограничен **300 000 000 байт**. `build-image.sh` проверяет готовый файл и завершается ошибкой при превышении. Это только gate: до запуска полной сборки нельзя утверждать, что профиль уже укладывается в лимит.

Профиль намеренно выбирает `linux-firmware-none` вместо meta-package со всеми firmware, не включает браузеры/OBS/мессенджеры и не включает аппаратные Vulkan ICD. Он содержит Mesa Gallium (в том числе llvmpipe для software OpenGL) и software Vulkan через Mesa swrast; launcher устанавливает Sway/Mesa из локального ISO repository, если носитель доступен, иначе из Alpine repositories. App Center предлагает Intel, AMD/RADV, Nouveau и Virtio Vulkan packages, а также device-specific firmware для Intel/AMD/NVIDIA для установки после старта. Это не гарантирует поддержку каждой модели: proprietary NVIDIA stack не включён, Nouveau и firmware зависят от конкретного GPU, а фактический OpenGL/Vulkan нужно тестировать на оборудовании.

Сеть при старте настраивается через OpenRC/ifupdown DHCP для `eth0`. Это bootstrap для wired network; Wi-Fi требует настройки интерфейса и подходящей firmware. Устройство без доступной сети может загрузиться в Alpine shell, но не сможет скачать пакеты, которых нет на boot medium.

## Проверки и известные ограничения

На момент добавления этих файлов Alpine ISO **не собирался и не загружался**. Нет проверенного размера файла, QEMU/UEFI boot smoke, подтверждённого DHCP, подтверждения работы sway/seatd, фактического APK install test или GPU test. Старые C_OS `make test`, C_OS i386/x86_64 kernel builds и legacy QEMU проверки не являются Linux-проверками.

Перед переводом `make iso`, GitHub Actions и release artifacts на Alpine нужно выполнить:

1. `make alpine-iso` с выбранной веткой Alpine и проверить полученный размер ≤ 300 000 000 байт.
2. BIOS/UEFI boot-smoke Linux ISO, проверку OpenRC и DHCP, вход в Sway и запуск Launcher/App Center.
3. Тест реальной установки и запуска OBS и хотя бы одного мессенджера через `apk add`.
4. GPU тесты с Mesa software fallback и подходящими Intel/AMD/NVIDIA открытыми драйверами; отдельно проверить случаи без firmware и без сети.
5. После успешных проверок сделать Alpine ISO основным build artifact; не использовать VMX smoke-пробы или прежний bare-metal C_OS ELF как замену Linux.
