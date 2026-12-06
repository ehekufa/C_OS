# C_OS — Bare-Metal x86 OS (Independent Desktop + Built-in Browser)

Самостоятельная bare-metal ОС для **x86 (i386) и x86_64** с нативным графическим потоком **установщик → загрузка → OOBE → рабочий стол C_OS**. Цель `i386` остаётся вариантом по умолчанию; отдельная экспериментальная цель `ARCH=x86_64` собирает ELF64, переходит в long mode через Multiboot2 и настраивает 4-уровневые таблицы страниц. Обе цели используют ту же оболочку: выбор языка, условия предварительной версии и Live-сеанса, региона, раскладки и имени профиля с опциональным сохранением VFS-снимков; фирменные обои, ярлыки, нижняя панель задач, список приложений и быстрые настройки. Оболочка сохраняет знакомую логику настольных ОС, но использует собственные цвета, геометрию и орбитальный знак C_OS; доступны файловый менеджер, настройки, терминал и браузер. Система написана без ядра Linux и стандартной библиотеки (`-ffreestanding -nostdlib`) на x86 Assembly, C11 и C++17; активный GUI — нативный framebuffer-рендерер, без LVGL и PlutoVG.

**Важно:** это демонстрационный Live-установщик, а не полноценная установка ОС на диск: C_OS по-прежнему загружается с ISO. Добавлены polling-драйвер legacy ATA PIO (LBA28) и собственный формат снимков C_OSFS для файлов и параметров VFS. На полностью пустом raw IDE-диске размером до 64 MiB первый save создаёт C_OSFS; крупные, занятые и неизвестные диски не форматируются и остаются нетронутыми. Без диска данные остаются в RAM и исчезают при выключении. C_OSFS не является FAT/ext и пока не поддерживает разделы, SATA/AHCI, NVMe, DMA или импорт файлов с хоста.

Загрузочный образ `c_os.iso` (GRUB2 Multiboot1/Multiboot2 с быстрым графическим экраном загрузки ~0.8 с) автоматически собирается и проверяется в **GitHub Actions** (`.github/workflows/build-iso.yml`).

---

## Стек и архитектура

| Уровень | Язык | Компоненты |
|---|---|---|
| **Загрузка и низкий уровень (`boot/*.S`, `arch/x86_64/`)** | Чистый x86 Assembly (Intel syntax) | Для i386 — Dual-header **Multiboot 1 + Multiboot 2**; для x86_64 — отдельный Multiboot2-вход с переходом в long mode и 4-уровневым identity map. Обе цели запрашивают линейный framebuffer **`1280×720×32`** с fallback modes; общие компоненты встраивают векторные `.ttf`, инициализируют GDT/TSS, IDT, `ISR 0..31`, `IRQ 0..15`, CPUID и блочные операции. |
| **Ядро и драйверы (`kernel/`)** | Freestanding C11 | Контроллер прерываний **8259A PIC**, таймер **PIT 8254 (1000 Гц)**, часы **CMOS RTC**, сканер **PCI (`0xCF8`/`0xCFC`)**, polling-драйвер legacy **ATA PIO LBA28** (до четырёх IDE-устройств; без DMA/AHCI/NVMe), transactional snapshot store **C_OSFS** поверх raw ATA sectors, прямой драйвер **Bochs/QEMU/VirtualBox BGA** (`0x01CE`/`0x01CF`) с приоритетом **`1280×720×32`** и fallback на режим GRUB, **PS/2 keyboard/IntelliMouse**, heap до **96 МБ**, иерархическая VFS с файловыми/настроечными снимками. |
| **Сеть (`kernel/drivers/ne2k.c`, lwIP 2.2.1)** | Freestanding C11 | Драйвер PCI **NE2000/RTL8029**, Ethernet + IPv4, ARP, DHCP, DNS, ICMP, UDP и TCP; сетевой опрос без потоков через главный цикл ОС. Для доступа наружу эмулятору нужен настроенный v86 relay или QEMU user-net. |
| **Графический движок и оболочка (`gui/`)** | Freestanding C11/C++17 | Нативный программный рендерер для 32-bpp framebuffer, dirty-region обновления и шрифты TrueType через `stb_truetype`; интерактивный Live-установщик/OOBE и самостоятельная оболочка C_OS со списком приложений, нижней панелью задач и быстрыми настройками; фирменные розово-фиолетово-голубые обои и оригинальный орбитальный знак. |

---

## Встроенные нативные C++ приложения

1. **C_OS Showcase** — интерактивная витрина нативного интерфейса: системные цвета и формы, элементы управления, индикатор задач, диалоговые окна и уведомления.
2. **C_OS Browser (упрощённый текстовый браузер)** — нативный интерфейс с адресной строкой, навигацией и вкладками. Сетевые запросы проходят через существующий HTTP/HTTPS API с TLS-проверкой сертификатов, редиректами и chunked-ответами. HTML показывается как извлечённый текст со ссылками; CSS и изображения не рендерятся. Для страниц сохранено ограниченное sandbox-исполнение inline/внешних скриптов в MJS (до 8 КиБ исходника и 50 000 инструкций на запуск), но полноценные DOM и JavaScript API не реализованы. `about:support` показывает состояние виртуальной сети.
3. **Settings (Настройки системы)** — восемь акцентных палитр C_OS и четыре оригинальных розово-фиолетово-голубых обоев (`C_OS Prism`, `Pink Orbit`, `Violet Lift`, `Blue Hour`), светлая/тёмная тема, звук, питание ACPI (`Reboot` / `Power Off`), язык (`Русский` / `English`).
4. **Files (Файловый менеджер)**, **Terminal (`Ctrl+Alt+T`)**, **Text Editor** (редактирование `/home/user/index.html` и текстовых файлов в VFS), **System Monitor**, **App Store** и **Amberol Music Synth**.

---

## `.cxe` — контейнер приложений C_OS

В проект добавлен формат CXE v2 и стандартно-библиотечная утилита для упаковки APK/EXE в `.cxe`, проверки целостности и восстановления исходных байтов; старые контейнеры v1 тоже читаются:

```bash
python3 tools/cxe.py convert MyApp.apk -o MyApp.cxe
python3 tools/cxe.py convert Setup.exe -o Setup.cxe --name "Setup"
python3 tools/cxe.py inspect MyApp.cxe
python3 tools/cxe.py extract MyApp.cxe -o MyApp-restored.apk
make test
```

CXE хранит JSON-манифест и исходный файл с SHA-256; это контейнер, а не перевод APK/EXE в новый исполняемый код. In-memory VFS поддерживает бинарные blobs точного размера и сохраняет их в C_OSFS-снимках; Files не отправляет их в текстовый редактор и проверяет структуру/контрольные суммы CXE, если blob уже находится в VFS. В ядре появился экспериментальный синхронный `process_run_native`: он готовит отдельный page directory, копирует плоский i386-образ и стек в user pages, делает CPL3-переход через `iret` и возвращается по `int 0x80` (только `exit`; неизвестные вызовы дают `-ENOSYS`), пользовательской ошибке или лимиту PIT-тиков; регистры общего назначения очищаются перед входом в CPL3. У механизма нет syscall для вывода/аргументов, он не подключён к Files/CXE и ещё не прошёл boot-тест в эмуляторе. `make test` проверяет только управление процессом на hosted-моках, а не настоящий переход привилегий или таблицы страниц. Для аппаратного smoke-теста добавлены `make process-boot-iso` и `make process-boot-test`; hosted paging-регрессия подтверждает, что при отображении кода по `0x40000000` соседняя `0x40001000` остаётся present supervisor-страницей, поэтому проба ожидает #PF error `5`. Это проверка логики таблиц страниц, не аппаратного CPL3-перехода. Попытка `make process-boot-iso` остановилась на отсутствующем `grub-mkrescue`; QEMU/xorriso в среде тоже не найдены, поэтому загрузка не проверена. В обеих архитектурных целях пока не включён NX/W^X, а страницы плоского образа доступны user-коду на запись и исполнение; это заготовка для разработки, не готовая безопасная песочница. Импорт файлов с хоста, USB или сети пока не реализован. Постоянные VFS-снимки поддерживаются в C_OSFS на полностью пустом raw IDE-диске до 64 MiB или ранее созданном C_OSFS-томе; более крупные пустые диски, полноценная установка ОС и совместимость с FAT/ext пока не поддерживаются. Для EXE есть kernel-side parser PE32 i386 и PE32+ AMD64 и статический materializer в буфер: он копирует секции, применяет HIGHLOW/DIR64 relocations для import-free образов и отклоняет malformed relocations/imports. Код не подключён к Files/CXE, не создаёт процесс и не запускает файл. Цель сборки по умолчанию `i386` оставляет ядро 32-битным. Отдельная экспериментальная `ARCH=x86_64` цель собирает 64-битное ядро; CPL3-заготовка рассчитана только на i386-совместимые payload в compatibility mode, native AMD64 process ABI не реализован. `make ARCH=x86_64 process-boot-test` запускает ту же аппаратную smoke suite для проверки этого compatibility-перехода в QEMU; GitHub Actions выполняет её отдельно. PE32+ materialization сама по себе не создаёт процесс и не запускает x64-код. Для APK добавлены ограниченный kernel-side in-memory ZIP/raw-DEFLATE reader и metadata reader для DEX 035–039. ZIP-парсер проверяет границы, безопасные имена и CRC, извлекает `stored`/`deflate` entries и читает UTF-8 binary AndroidManifest.xml (package, launcher activity, permissions). DEX-парсер проверяет header/map/index references и внутренние Adler-32/SHA-1 поля, позволяет читать MUTF-8 strings, class definitions и method IDs. Внутренние хэши DEX не заменяют подпись APK или проверку доверенного издателя; class-data и bytecode не разбираются, Android runtime не реализован, APK-код запускать нельзя. В C_OS нет Windows API/Wine, Android ART/Dalvik и интегрированного загрузчика приложений, поэтому APK и EXE пока нельзя запускать внутри ОС. Бинарная раскладка описана в [`docs/cxe-format.md`](docs/cxe-format.md); порядок работ по запуску нативных C_OS-приложений, Windows PE32 и Android APK — в [`docs/cxe-runtime-roadmap.md`](docs/cxe-runtime-roadmap.md).

---

## Виртуальная сеть и ограничения браузера

Ядро автоматически ищет PCI-адаптер NE2000, который эмулирует v86, запускает DHCP и обслуживает Ethernet-пакеты через lwIP. При наличии шлюза это даёт гостю IPv4/DNS/TCP. Браузер использует существующие HTTP/HTTPS API с проверкой TLS и отображает извлечённый из HTML текст и ссылки; CSS и изображения не рендерятся, а JavaScript ограничен песочницей MJS без полноценного DOM. TLS, relay и сетевой обмен в самом v86/Arena пока требуют runtime-проверки; без relay и DHCP внешний доступ не появится.

**v86/Arena:** одного NE2000 недостаточно — хост v86 должен подключить сетевой relay, который выдаёт DHCP и проксирует Ethernet наружу. Для встроенного v86 это задаётся в его конфигурации, например:

```javascript
net_device: { relay_url: "wss://relay.widgetry.org/" }
```

Если Arena запускает v86 с backend `inbrowser` или вообще без `net_device.relay_url`, гостевая сеть не получит доступ в Интернет. Этот репозиторий содержит драйвер и сетевой стек, но не управляет конфигурацией эмулятора Arena.

**QEMU:** `make run` создаёт при отсутствии чистый 64 MiB `build/c_os-data.raw`, подключает его как IDE primary master и оставляет NE2000 на user-mode NAT. В C_OS терминал `storage` показывает состояние диска и C_OSFS generation. Для ручного запуска подключите отдельный raw-файл через `-drive file=c_os-data.raw,format=raw,if=ide,index=0` и сеть через `-netdev user,id=net0 -device ne2k_pci,netdev=net0`.

C_OSFS — небольшой собственный формат снимка VFS, не FAT/ext и не раздел: два чередующихся слота с CRC защищают предыдущий commit от незавершенной записи; максимум снимка — 8 MiB. Драйвер использует polling ATA PIO/LBA28 и legacy IDE-порты. Система автоматически пишет только в уже распознанный C_OSFS или полностью нулевой raw-диск размером не более 64 MiB, проверяя каждый его сектор; большие, неизвестные и размеченные диски остаются нетронутыми. Это сохраняет файлы VFS, OOBE/locale и параметры темы, но не устанавливает ядро на диск. `make storage-boot-test` выполняет холодный перезапуск QEMU на том же диске, проверяя чтение/запись и восстановление снимка. Детали протокола, on-disk layout и write-safety policy описаны в [`docs/storage.md`](docs/storage.md).

---

## Vectras VM

Для Vectras Community в Actions дополнительно собирается ROM-пакет `.cvbi`; аппаратный профиль и ограничения описаны в [`docs/vectras-vm.md`](docs/vectras-vm.md). Импортировать нужно именно файл `.cvbi` из одноимённого Actions-артефакта, а не открывать `c_os.iso` как самостоятельную VM. Пакет содержит конфигурацию Vectras, ISO как загрузочный CD/DVD и новый пустой 64 MiB IDE-диск для данных. Headless QEMU проходит в CI, но импорт и работа GUI внутри Android-приложения Vectras ещё не проверены.

## Получение загрузочных артефактов из GitHub Actions

При каждом `push` или `pull_request` workflow **Build Bootable C_OS ISO** автоматически:
1. Запускает hosted-набор `make test`.
2. Собирает `build/kernel.elf` и загрузочный `c_os.iso` через `grub-mkrescue`.
3. Проверяет заголовки `Multiboot1` и `Multiboot2` утилитой `grub-file`.
4. Выполняет smoke-тест загрузки ISO в `qemu-system-i386`.
5. Отдельно собирает тестовое ядро и запускает CPL3 process-boundary smoke suite в QEMU.
6. Создаёт временный raw IDE-диск и запускает две QEMU-сессии, проверяя ATA PIO запись, reboot/remount и восстановление файла и настроек.
7. Создаёт Vectras Community ROM-пакет `build/c_os-vectras.cvbi` (конфигурация `rom-data.json`, загрузочный `c_os.iso` и пустой `c_os-data.img` размером 64 MiB).
8. Собирает отдельную x86_64-цель, проверяет Multiboot2, запускает headless QEMU smoke test до инициализации framebuffer и отдельную compatibility-mode CPL3 suite.
9. Загружает i386 ISO/ядро как **`c_os-25.10-questing-quokka-x86-iso`**, `.cvbi` как **`c_os-25.10-questing-quokka-vectras-cvbi`**, а x86_64 ISO/ядро как **`c_os-x86_64-iso`** на вкладку **Actions**.

---

## Локальная сборка и запуск

### Зависимости (Ubuntu / Debian)
```bash
sudo apt-get update
sudo apt-get install -y build-essential gcc-multilib g++-multilib binutils \
  grub-common grub-pc-bin grub-efi-amd64-bin xorriso mtools qemu-system-x86
```

### Сборка ISO и запуск в QEMU (режим по умолчанию 1280×720×32)
`make iso` проверяет готовый образ и завершается ошибкой, если его размер превышает 150 000 000 байт (150 MB).

```bash
make iso
make vectras-cvbi  # создаст build/c_os-vectras.cvbi для импорта в Vectras Community
make run            # создаст build/c_os-data.raw (64 MiB), если файла ещё нет
```

Опциональная сборка и запуск экспериментального x86_64-варианта (отдельный ELF, ISO и data-диск; i386-цель по умолчанию не меняется):

```bash
make ARCH=x86_64 kernel
make ARCH=x86_64 iso
make ARCH=x86_64 run
```

x86_64 ISO использует Multiboot2 и `iso/boot/grub/grub-x86_64.cfg`. В GitHub Actions он проходит отдельную сборку и QEMU boot smoke test и публикуется артефактом `c_os-x86_64-iso`; штатные i386/Vectras артефакты остаются прежними.

Для Vectras Community скачайте Actions-артефакт `c_os-25.10-questing-quokka-vectras-cvbi`, извлеките из внешнего ZIP файл `c_os-vectras.cvbi` и импортируйте его через **Import ROM**. Это Vectras-пакет; отдельное тестирование его импорта и запуска на Android всё ещё требуется.

Ручной запуск с постоянным raw-диском:
```bash
truncate -s 64M c_os-data.raw   # нужно только для нового чистого диска
qemu-system-i386 -cdrom c_os.iso -m 256M -vga std \
  -drive file=c_os-data.raw,format=raw,if=ide,index=0 \
  -netdev user,id=net0 -device ne2k_pci,netdev=net0
```

Для сети в **VirtualBox** включите Adapter 1, выберите **NAT** и тип **Intel PRO/1000 MT Desktop (82540EM)**, а также проверьте, что отмечен пункт «Кабель подключён». Ядро использует уже включённый в репозиторий lwIP и драйвер Intel E1000 для этого адаптера; NE2000 сохранён для QEMU/Vectras. После старта C_OS получает адрес по DHCP. Эмулируемый VirtualBox PCnet пока не поддерживается.

`make test` запускает hosted ATA/VFS/C_OSFS mocks. Аппаратный двухзагрузочный тест доступен командой `make storage-boot-test` (нужны `grub-mkrescue`, `xorriso`, `qemu-system-i386`). Образ `c_os.iso` также можно подключить как CD/DVD в **VirtualBox** или **VMware**, но для сохранения данных отдельно подключите чистый raw IDE-диск; C_OSFS пока не предназначен для существующих разделов или установки ОС.
