# C_OS Buildroot live-образ

## Архитектура

`buildroot/` — external tree Buildroot с defconfig C_OS, фрагментами конфигурации ядра, rootfs overlay и post-build интеграцией. Исходники Buildroot загружаются по закреплённым commit и SHA-256 из `buildroot/buildroot.lock` и кешируются в игнорируемом каталоге `build/`. Buildroot собирает ядро и пользовательские компоненты из исходников; инструменты сборщика не копируются в базовый target rootfs. В обычных push и pull request CI используется закреплённый внешний Bootlin cross-toolchain, поэтому GCC не компилируется при каждом изменении. Workflow вручную и релизные теги `v*` собирают полный внутренний GCC из исходников. Для этих двух профилей разделены каталоги output, скачанных файлов и ccache; ABI-маркер ISO определяется по реально выбранному compiler sysroot.

Целевая система x86_64 использует glibc и небольшой BusyBox/init userspace. В базовом образе нет GCC, пакетов Arch, X11, Wayland или тяжёлой desktop-среды. На `tty1` автоматически запускается небольшой keyboard-driven framebuffer UI: он пишет прямо в `/dev/fb0`, показывает Home/Ran/Wi-Fi/System/Console и использует только libc и Linux fbdev. Доступ к framebuffer выдаётся только пользователю `coslive`; serial-консоль остаётся обычной оболочкой. Для HTTPS-загрузок используются curl/OpenSSL и CA bundle. Проводной DHCP запускается при старте; Wi-Fi поддерживают `iw`, `wpa_supplicant`, выбранные firmware и команда `cos wifi`. Live-изменения хранятся только в RAM.

ISO загружается через BIOS и UEFI и содержит сжатый initramfs. `tools/verify_c_os_iso.py` проверяет нужные загрузочные файлы, El Torito entries и завершится ошибкой, если ISO больше 150 МиБ. UI собирается как локальный Buildroot-пакет без внешних библиотек; тяжёлый display stack не расходует доступный небольшой лимит на интерфейс.

## Ran и C

`buildroot/ran.lock` фиксирует commit Ran, версию, codeload URL и SHA-256 архива. Post-build hook собирает relocatable Singularity SDK, проверяет `singularity check`, затем на машине сборки компилирует и запускает небольшой пример Ran-to-C11 FFI. SDK статически слинкован для переносимости. В live-системе `singularity check` не требует C-компилятора; `build`/`run` используют `CC` и доступны после `cos install gcc`.

## Дополнительный GCC SDK

`make gcc-package` просит Buildroot экспортировать relocatable SDK и создаёт:

- `out/cos-gcc-x86_64.tar.gz`
- `out/cos-gcc-x86_64.tar.gz.sha256`

В source-built профиле закреплённый Buildroot собирает glibc 2.44; сборка определяет версию по `features.h` фактического cross-compiler и записывает ABI в `/etc/c-os/abi` и метаданные SDK. Поэтому release ISO и SDK имеют одинаковый `x86_64-glibc-2.44`; fast CI ISO аналогично записывает версию выбранного Bootlin sysroot. Хотя GNU target tuple компилятора имеет префикс, сам он запускается в C_OS и собирает программы для того же target. Установщик предоставляет команды `gcc` и `cc`, выполняет `relocate-sdk.sh` и размещает SDK в `~/.local/opt/cos-gcc-x86_64`. До распаковки он проверяет откреплённую RSA/SHA-256 подпись по публичному ключу из ISO, SHA-256, точный ABI-идентификатор и допустимые пути архива. Общий каталог пакетов, разрешение зависимостей и обновление произвольных пакетов — будущая работа.

На ветках и pull request GitHub Actions загружает ISO и SDK как тестовые артефакты; они не подписаны и `cos install gcc` их не принимает. Для тега `v*` нужен secret репозитория `COS_GCC_RELEASE_SIGNING_KEY` с отдельным RSA private PEM. Workflow получает из него публичный ключ и встраивает в ISO, подписывает GCC archive, проверяет подпись и публикует ISO, SDK, checksum и `.sig` в GitHub Release. Создайте ключ командой `openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072`, задайте Actions secret через `gh secret set COS_GCC_RELEASE_SIGNING_KEY` и никогда не добавляйте закрытый ключ в Git. Локальные образы без встроенного публичного ключа откажутся устанавливать GCC.

## Пересборка и очистка

```bash
make test
make verify-iso                    # внутренний GCC, сборка из исходников
BUILDROOT_PROFILE=fast make verify-iso # внешний Bootlin toolchain, быстрый ISO-профиль
make gcc-package                   # внутренний GCC плюс SDK
make bundle
make ran-test
make clean
make distclean
```

`make clean` удаляет output обоих профилей Buildroot, staging-сборку Ran и артефакты. `make distclean` дополнительно удаляет скачанные архивы исходников Buildroot, профильно-разделённые download-кеши и ccache. Отслеживаемые исходники эти команды не меняют.

## Ограничения

- Только x86_64; пока нет установщика на диск и постоянной rootfs.
- Первый optional toolchain рассчитан на C; C++ и обширного каталога пакетов нет.
- Framebuffer workspace — ограниченный keyboard-only интерфейс, а не полноценный desktop: нет оконного менеджера, указателя, X11 или Wayland. При отсутствии рабочего framebuffer остаётся текстовая консоль.
- Старый профиль Archiso выведен из эксплуатации. Отдельный bare-metal прототип остаётся в репозитории, но этой Linux-сборкой не используется.
