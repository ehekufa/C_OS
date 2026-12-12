# C_OS Linux: сборка, загрузка и ограничения

## Целевой образ

C_OS собирается как Alpine Linux **3.25 x86_64** live ISO. Профиль `c_os` использует Alpine `mkimage.sh`, штатный Linux init и предварительно собранный Alpine kernel flavor `linux-virt`. Это убирает компиляцию ядра из CI и даёт быстрый QEMU/virtio boot, но физические Wi-Fi-адаптеры и аппаратные GPU вне набора `virt` драйверов не поддерживаются этим kernel flavor.

В образе находятся Wayland/Sway, foot, wofi, waybar, Mesa Gallium с llvmpipe и C_OS Launcher/App Center. Большие приложения, Vulkan hardware ICD и полная коллекция firmware не включаются автоматически. Профиль ограничивает размер ISO **300 000 000 байт**; сборщик и CI повторно проверяют фактический размер.

## Сборка

```sh
make alpine-test
make alpine-iso
```

Сборку можно выполнять на Alpine Linux с root-доступом или через Docker. При необходимости параметры задаются через make:

```sh
make alpine-iso ALPINE_VERSION=3.25 ALPINE_BRANCH=3.25-stable ISO_MAX_BYTES=300000000
```

Скрипт `tools/alpine/build-image.sh` проверяет репозитории, разрешает набор optional-пакетов App Center через `apk --simulate`, обновляет shallow checkout `aports` и собирает ISO с готовым `linux-virt` APK — ядро из исходников не компилируется. GitHub Actions сохраняет `aports`, APK cache и промежуточные секции `mkimage`; при неизменном профиле это позволяет повторно использовать скачанные пакеты и готовые секции образа. Профиль не включает кастомные драйверы Wi-Fi и физических GPU.

ISO по умолчанию: `build/alpine-c-os-3.25/out/c_os-alpine.iso`.

## Загрузка и CI

`.github/workflows/build-iso.yml` запускает helper tests, сборку образа, контроль размера и 20-секундный QEMU boot smoke с user-mode NAT. Smoke проверяет Linux kernel banner, запуск `/init` или `/sbin/init`, отсутствие kernel panic и получение гостем DHCP IPv4-адреса; он также сохраняет экран и serial log. Артефакты доступны в Actions run; ISO публикуется лишь после успешной сборки и size check.

QEMU-тест подтверждает локальный DHCP от виртуального NAT, но **не** доказывает доступ к внешнему интернету/DNS, вход в Sway, установку optional APK или корректность конкретной видеокарты. Эти сценарии по-прежнему требуют отдельной проверки. Локальный QEMU smoke:

```sh
python3 tools/alpine/qemu_smoke.py \
  --iso build/alpine-c-os-3.25/out/c_os-alpine.iso \
  --output-dir build/alpine-c-os-3.25/qemu-smoke \
  --seconds 20
```

## Первый запуск

На live-системе Launcher позволяет установить/запустить Sway, открыть App Center, настроить проводную сеть или запустить `setup-alpine`. Пакеты, поставляемые на ISO, устанавливаются из локального APK-репозитория на загрузочном носителе; для optional-пакетов нужен внешний интернет. Образ явно включает Alpine `ifupdown-ng`, `iproute2-minimal` и DHCP-клиент; live overlay включает `networking` в default runlevel и запрашивает DHCP на `eth0`. Пункт «Configure networking» показывает уже полученный адрес и не перезапускает рабочее соединение. В VirtualBox для гостевой сети используйте включённый адаптер с NAT и подключённым виртуальным кабелем; проброс портов для исходящего интернета не нужен. `network-extras` намеренно не включён: он подтягивает `vlan`, конфликтующий с Alpine `ifupdown-ng`. Штатный `linux-virt` не содержит физических Wi-Fi-драйверов; `iw`, `wpa_supplicant` и firmware сами по себе не добавят отсутствующий в kernel driver.

При запуске Sway сначала используется автоматический рендерер с `WLR_NO_HARDWARE_CURSORS=1`. Если compositor завершился с ошибкой, Launcher повторяет запуск с `WLR_RENDERER=pixman`, `LIBGL_ALWAYS_SOFTWARE=1` и `MESA_GL_VERSION_OVERRIDE=3.3`. Для принудительной software-попытки можно задать `C_OS_FORCE_SOFTWARE_RENDERER=1` перед запуском Launcher. Наличие llvmpipe/Pixman позволяет иметь fallback, но не обещает аппаратное ускорение или поддержку каждой GPU.

`setup-alpine` может переразметить или перезаписать выбранный диск. Сначала пробуйте образ в VM и не запускайте установку на носителе с нужными данными.

## Приложения и размер

Браузеры, почта, чаты, видеоплеер, запись экрана, Vulkan ICD и device firmware остаются опциональными. Они устанавливаются из Alpine repositories через `apk`. См. [каталог App Center](linux-app-runtime.md) и его ограничения по размеру/runtime.
