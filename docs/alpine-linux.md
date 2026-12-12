# C_OS Linux: сборка, загрузка и ограничения

## Целевой образ

C_OS собирается как Alpine Linux **3.25 x86_64** live ISO. Профиль `c_os` использует Alpine `mkimage.sh`, штатный Linux init и компактный flavor `linux-cos`, сформированный из Alpine `linux-lts` recipe. Конфигурация начинается с Alpine `virt.x86_64.config` и добавляет выбранные распространённые графические, Ethernet и Wi-Fi модули.

В образе находятся Wayland/Sway, foot, wofi, waybar, Mesa Gallium с llvmpipe и C_OS Launcher/App Center. Большие приложения, Vulkan hardware ICD и полная коллекция firmware не включаются автоматически. Профиль ограничивает размер ISO **300 000 000 байт**; сборщик и CI повторно проверяют фактический размер.

## Сборка

```sh
make alpine-test
make alpine-iso
```

Сборку можно выполнять на Alpine Linux с root-доступом или через Docker. При необходимости параметры задаются через make:

```sh
make alpine-iso ALPINE_VERSION=3.25 ALPINE_BRANCH=3.25-stable ISO_MAX_BYTES=300000000 C_OS_KERNEL_JOBS=2
```

Скрипт `tools/alpine/build-image.sh` проверяет репозитории, разрешает набор optional-пакетов App Center через `apk --simulate`, скачивает ветку `aports`, формирует compact kernel config и собирает локальный `linux-cos` APK. Для сборки используется `C_OS_KERNEL_JOBS=2`: Alpine `abuild` переводит `JOBS` в `MAKEFLAGS`, `SAMUFLAGS` и уровни параллелизма прочих build tools. Это ускоряет компиляцию относительно serial build, сохраняя ограниченный пик памяти. `USE_CCACHE=1` использует отдельный кэш компилятора; GitHub Actions сохраняет его между запусками (до 2 GiB); кэш восстанавливается и при изменениях конфигурации ядра, поскольку `ccache` сам проверяет компилятор, параметры и исходники. Первая холодная сборка кэш ещё не использует и всё ещё является самым медленным запуском.

ISO по умолчанию: `build/alpine-c-os-3.25/out/c_os-alpine.iso`.

## Загрузка и CI

`.github/workflows/build-iso.yml` запускает helper tests, сборку образа, контроль размера и 20-секундный QEMU boot smoke. Smoke проверяет наличие Linux kernel banner, запуск `/init` или `/sbin/init`, отсутствие kernel panic, а также сохраняет экран и serial log. Артефакты доступны в Actions run; ISO публикуется лишь после успешной сборки и size check.

Этот тест **не** доказывает получение DHCP lease, вход в Sway, установку optional APK или корректность конкретной видеокарты. Перед выпуском следует проверять эти сценарии отдельно. Локальный QEMU smoke:

```sh
python3 tools/alpine/qemu_smoke.py \
  --iso build/alpine-c-os-3.25/out/c_os-alpine.iso \
  --output-dir build/alpine-c-os-3.25/qemu-smoke \
  --seconds 20
```

## Первый запуск

На live-системе Launcher позволяет установить/запустить Sway, открыть App Center, запросить настройку проводной сети или запустить `setup-alpine`. Live overlay настраивает DHCP для `eth0`. Для Wi-Fi могут потребоваться `iw`, `wpa_supplicant` и firmware пакеты конкретного устройства.

При запуске Sway сначала используется автоматический рендерер с `WLR_NO_HARDWARE_CURSORS=1`. Если compositor завершился с ошибкой, Launcher повторяет запуск с `WLR_RENDERER=pixman`, `LIBGL_ALWAYS_SOFTWARE=1` и `MESA_GL_VERSION_OVERRIDE=3.3`. Для принудительной software-попытки можно задать `C_OS_FORCE_SOFTWARE_RENDERER=1` перед запуском Launcher. Наличие llvmpipe/Pixman позволяет иметь fallback, но не обещает аппаратное ускорение или поддержку каждой GPU.

`setup-alpine` может переразметить или перезаписать выбранный диск. Сначала пробуйте образ в VM и не запускайте установку на носителе с нужными данными.

## Приложения и размер

Браузеры, почта, чаты, видеоплеер, запись экрана, Vulkan ICD и device firmware остаются опциональными. Они устанавливаются из Alpine repositories через `apk`. См. [каталог App Center](linux-app-runtime.md) и его ограничения по размеру/runtime.
