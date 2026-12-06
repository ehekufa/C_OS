# C_OS — минимальная Linux live-система, собранная из исходников

C_OS — собственная минимальная система x86_64, собранная из ядра Linux и отдельных компонентов. **Buildroot используется только как система сборки**: в образ не копируется готовый Arch или другой дистрибутивный rootfs.

Базовый ISO ограничен **150 МиБ** проверкой в CI. GCC намеренно не включён в базовую систему: по команде `cos install gcc` загружается отдельный SDK из релизов C_OS. На локальном `tty1` автоматически запускается лёгкое framebuffer-рабочее пространство C_OS; оно рисуется напрямую в `/dev/fb0` и не требует X11, Wayland или тяжёлой desktop-среды. Последовательная консоль остаётся обычной оболочкой для headless-систем и тестов.

## Состав

- Linux 6.18 LTS, собранный из исходников; загрузка BIOS и UEFI.
- Rootfs C_OS на glibc, BusyBox init, Bash, GNU Make, curl с TLS, CA-сертификатами, DHCP и небольшими CLI-инструментами Wi-Fi.
- Временная учётная запись `coslive`. Rootfs работает из RAM; установщика и сохранения данных пока нет.
- Клавиатурный framebuffer UI с разделами Home, Ran, Wi-Fi, System и Console; без X11/Wayland и сторонних GUI-библиотек.
- Ran/Singularity `1.0.1-alpha.1`, закреплённый на commit `712310006485b6a26e8d1139a9c709ea82e79707`. SDK собирается из исходников; проверка Ran-кода работает без GCC.
- Пример FFI между Ran и C11 в `/usr/share/c-os/examples/`.
- `cos install gcc` загружает x86_64 GCC SDK из релиза C_OS, проверяет откреплённую RSA/SHA-256 подпись, SHA-256 и точный ABI-идентификатор x86_64/glibc до распаковки, затем выполняет релокацию и устанавливает `gcc`/`cc` в `~/.local/bin`. Публичный ключ включается в подписанный ISO. C++ в первом SDK нет.

Пакеты Arch не используются; GCC из репозиториев Arch не считается совместимым с ABI C_OS. `cos` пока умеет устанавливать только GCC SDK — это небольшой собственный механизм установки, а не универсальный менеджер пакетов с индексом зависимостей.

## Использование live-системы

После загрузки на локальном экране открывается framebuffer UI внутри временной сессии `coslive`; serial-консоль сразу даёт обычную оболочку. Стрелки и Enter открывают разделы, `1`–`5` выбирают их напрямую, `Esc` возвращает в меню, а `Q` или Console — в shell. В Wi-Fi можно нажать `S` для сканирования или `I` для статуса. Проводные интерфейсы получают адрес по DHCP. Подключиться к Wi-Fi можно из shell:

```text
cos wifi scan
cos wifi connect "имя сети"   # пароль будет запрошен без отображения на экране
```

Если HTTPS-загрузка не работает из-за неверного времени, подключитесь к сети и выполните `cos time sync`. Затем установите C toolchain:

```text
cos install gcc
gcc --version
```

`singularity check project.rn` работает без GCC. `singularity build` и `singularity run` компилируют сгенерированный C-код, поэтому им нужен дополнительный SDK. Пример сборки C-программы:

```text
gcc -std=c11 hello.c -o hello
./hello
```

GCC SDK и создаваемые файлы занимают RAM и пропадут после выключения. Удалить SDK до завершения сессии можно командой `cos remove gcc`.

## Сборка

Нужен Linux x86_64 и стандартные зависимости Buildroot. Для Ubuntu/Debian:

```bash
sudo apt-get install build-essential bc bison flex file gawk rsync unzip cpio \
  python3 python3-setuptools libncurses-dev libssl-dev libelf-dev libgmp-dev \
  libmpfr-dev libmpc-dev perl wget curl xorriso mtools dosfstools pkg-config \
  autoconf automake libtool gettext patch openssl
make test
make verify-iso
```

Скрипт загружает Buildroot `2026.11` из закреплённого GitHub source archive и сверяет SHA-256 из `buildroot/buildroot.lock`. Затем из исходников собираются ядро, rootfs, загрузчики GRUB для BIOS/UEFI и ISO. Ran загружается из закреплённого архива, проверяется, собирается и проходит тест FFI с C. Обычные push и pull request в GitHub Actions используют закреплённый внешний Bootlin cross-toolchain, чтобы не компилировать GCC на каждом CI-запуске; остальные пакеты, ядро, rootfs и ISO всё равно собираются из исходников. Релизные теги `v*` и ручной запуск workflow используют полный source-built внутренний GCC Buildroot.

```bash
make verify-iso  # полный source-built профиль и проверка размера/загрузочных файлов
BUILDROOT_PROFILE=fast make verify-iso # ускоренный ISO-профиль с внешним GCC toolchain
make gcc-package # source-built ISO и отдельный GCC SDK с checksum
make bundle      # ISO и SDK за один проход Buildroot плюс проверка ISO
make ran-test    # тест Ran SDK без сборки Linux
make clean       # удалить результаты сборки и артефакты
make distclean   # дополнительно удалить кеши исходников Buildroot
```

Результаты находятся в игнорируемых Git-каталогах `build/` и `out/`. GitHub Actions проверяет итоговую конфигурацию Buildroot, BIOS/UEFI-файлы и лимит размера, а затем загружает ISO в QEMU. Артефакты веток и pull request предназначены для проверки и не подписаны, поэтому `cos install gcc` им не доверяет. Тег `v*` публикует ISO и подписанные GCC-артефакты в релиз C_OS.

### Однократная настройка подписи релизов

Подпись выполняется отдельным RSA-ключом. Незашифрованный закрытый ключ хранится только в GitHub Actions repository secret `COS_GCC_RELEASE_SIGNING_KEY`. Публичный ключ выводится в release workflow и встраивается в ISO; в Git его добавлять не нужно. Создайте отдельный ключ и задайте secret репозитория:

```bash
openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out cos-gcc-release-private.pem
gh secret set COS_GCC_RELEASE_SIGNING_KEY < cos-gcc-release-private.pem
rm -f cos-gcc-release-private.pem
```

Считайте ключ долгосрочным секретом релизов и храните его резервную копию в зашифрованном виде вне репозитория. Не создавайте тег `v*`, пока secret не настроен. Локальный или development-образ без встроенного публичного ключа намеренно откажется устанавливать GCC.

## Границы текущего этапа

- Только x86_64; нет установщика на диск и постоянного хранилища.
- Лёгкий framebuffer UI не является полноценным desktop: пока нет оконного менеджера, мыши, X11 или Wayland. При отсутствии совместимого `/dev/fb0` сессия остаётся доступной в текстовой консоли.
- `arch/`, `boot/`, `kernel/`, `gui/`, `third_party/` и связанные файлы остаются историческими bare-metal прототипами; они не входят в эту Linux-сборку.
- Подробности о дереве Buildroot, ABI и релизном пакете — в [документации live-системы](docs/buildroot-live.md).
