# C_OS 1.0 — Bare-Metal x86 OS (Independent Desktop + Built-in Browser)

Самостоятельная bare-metal ОС C_OS 1.0 для **x86 (i386) и x86_64** с нативным графическим запуском: короткая заставка → первое OOBE → рабочий стол C_OS 1.0. В Live-сеансе установщик можно открыть клавишей **F2** на заставке; после завершённой первичной настройки следующие загрузки пропускают OOBE и сразу переходят к рабочему столу. Установочный ISO включает ядра обеих архитектур: пользователь выбирает i386 или x86_64, а выбранное ядро становится пунктом GRUB по умолчанию. Установщик записывает bootable hybrid-образ для BIOS/UEFI на выбранный диск и после перезагрузки запускает установленную систему; можно отказаться от записи и продолжить Live-сеанс. Цель `i386` остаётся вариантом сборки live-системы по умолчанию; отдельная цель `ARCH=x86_64` собирает ELF64 и переходит в long mode через Multiboot2. Обе цели используют ту же графическую оболочку, OOBE, VFS и C_OSFS.

**Безопасность установки:** запись разрешается только на полностью нулевой legacy IDE/ATA-диск не менее 128 MiB. Установщик проверяет ёмкость устройства и читает каждый сектор всего диска; любая найденная информация, ошибка чтения, неизвестная ёмкость или размер вне доступного LBA28-диапазона запрещают установку. Перед записью каждой части образа сектора проверяются повторно, данные читаются обратно, а загрузочный сектор записывается последним. Установка заменяет содержимое всего выбранного диска, поэтому не выбирайте носитель с нужными файлами. Схема установки и ограничения описаны в [`docs/system-install.md`](docs/system-install.md). C_OSFS занимает отдельную область после boot-образа и сохраняет VFS-снимки и параметры; это собственный формат, не FAT/ext. Поддержка SATA/AHCI, NVMe, USB storage, DMA и импорта файлов с хоста отсутствует.

Загрузочный образ `c_os.iso` (GRUB2 Multiboot1/Multiboot2 с короткой графической заставкой ~0,8 с) автоматически собирается и проверяется в **GitHub Actions** (`.github/workflows/build-iso.yml`).

## Сайт проекта

Адаптивный статический сайт C_OS находится в [`website/`](website/): фирменная визуальная система, интерактивная концепция рабочего стола, RU/EN-переключение и честное описание ограничений проекта. Сайт проверяется GitHub Actions и публикуется на [GitHub Pages](https://ehekufa.github.io/C_OS/) после одноразового выбора `Settings → Pages → Build and deployment → GitHub Actions` и push в `main`; локальный запуск описан в [`website/README.md`](website/README.md).

---

## Стек и архитектура

| Уровень | Язык | Компоненты |
|---|---|---|
| **Загрузка и низкий уровень (`boot/*.S`, `arch/x86_64/`)** | Чистый x86 Assembly (Intel syntax) | Для i386 — Dual-header **Multiboot 1 + Multiboot 2**; для x86_64 — отдельный Multiboot2-вход с переходом в long mode и 4-уровневым identity map. Обе цели запрашивают линейный framebuffer **`1024×600×32`** с fallback modes; общие компоненты встраивают векторные `.ttf`, инициализируют GDT/TSS, IDT, `ISR 0..31`, `IRQ 0..15`, CPUID и блочные операции. |
| **Ядро и драйверы (`kernel/`)** | Freestanding C11 | Контроллер прерываний **8259A PIC**, таймер **PIT 8254 (1000 Гц)**, часы **CMOS RTC**, сканер **PCI (`0xCF8`/`0xCFC`)**, polling-драйвер legacy **ATA PIO LBA28** (до четырёх IDE-устройств; без DMA/AHCI/NVMe), transactional snapshot store **C_OSFS** поверх raw ATA sectors, прямой драйвер **Bochs/QEMU/VirtualBox BGA** (`0x01CE`/`0x01CF`) с приоритетом **`1024×600×32`** и fallback на режим GRUB, **PS/2 keyboard/IntelliMouse**, heap до **96 МБ**, иерархическая VFS с файловыми/настроечными снимками. |
| **Сеть (`kernel/core/network.c`, `kernel/drivers/e1000.c`, `ne2k.c`, lwIP 2.2.1)** | Freestanding C11 | PCI **Intel E1000** с fallback на **NE2000/RTL8029**; Ethernet + IPv4, ARP, DHCP, DNS, ICMP, UDP и TCP в опрашиваемом `NO_SYS=1` режиме. В QEMU user-net boot-smoke проверяет DHCP и реальный HTTP-запрос через DNS/TCP; для доступа из v86/Arena хосту нужен настроенный network relay. |
| **Графический движок и оболочка (`gui/`)** | Freestanding C11/C++17 | Нативный программный рендерер для 32-bpp framebuffer, dirty-region обновления и шрифты TrueType через `stb_truetype`; интерактивный Live-установщик/OOBE и самостоятельная оболочка C_OS со списком приложений, нижней панелью задач и быстрыми настройками; розово-лавандовый градиент, светлые окна с контрастной рамкой и цветными кнопками управления. |

---

## Встроенные нативные C++ приложения

1. **C_OS Showcase** — интерактивная витрина нативного интерфейса: системные цвета и формы, элементы управления, индикатор задач, диалоговые окна и уведомления.
2. **C_OS Browser (упрощённый текстовый браузер)** — нативный интерфейс с адресной строкой, навигацией и вкладками. Сетевые запросы проходят через существующий HTTP/HTTPS API с TLS-проверкой сертификатов, редиректами и chunked-ответами. HTML показывается как извлечённый текст со ссылками; CSS и изображения не рендерятся. Для страниц сохранено ограниченное sandbox-исполнение inline/внешних скриптов в MJS (до 8 КиБ исходника и 50 000 инструкций на запуск), но полноценные DOM и JavaScript API не реализованы. `about:support` показывает состояние виртуальной сети.
3. **Settings (Настройки системы)** — девять акцентных палитр C_OS, включая Cyan, и пять вариантов обоев (`C_OS Prism`, `Pink Orbit`, `Violet Lift`, `C_OS Orbit`, `C_OS Gradient`), светлая/тёмная тема, звук, питание ACPI (`Reboot` / `Power Off`), язык (`Русский` / `English`). По умолчанию включены светлая оболочка и розово-лавандовый градиент C_OS Gradient.
4. **Files (Файловый менеджер)**, **Terminal (`Ctrl+Alt+T`)**, **Text Editor** (редактирование `/home/user/index.html` и текстовых файлов в VFS), **Task Manager**, **App Store** и **Amberol Music Synth**. В терминале есть `cd`, редактируемая командная строка, `history`/`ps`, `kill <app|sandbox>`, `run-demo`, `run-native` для плоских i386-тестов и `run-pe32` для ограниченного PE32-поднабора. `python hello.py` (также буквальный alias `rnython hello.py`) запускает встроенный ограниченный MiniPy: присваивания чисел/строк, арифметика и `print`, но не CPython, Lua или полноценные приложения; модуль можно исключить из сборки через `ENABLE_MINIPYTHON=0`.

Окна можно перетаскивать за заголовок или целиком с зажатой клавишей **Super**/**Alt**, привязывать к краям экрана и размещать сочетаниями с Super: `Super` открывает меню, `Super+D` показывает/восстанавливает рабочий стол, `Super+E` открывает Files, `Super+I` — Settings, `Super+Q` закрывает активное окно, `Super+1…9` переключает приложения панели задач, а `Super`+стрелки привязывают, разворачивают или сворачивают окно. Двойной щелчок заголовка также меняет режим развёртывания; `Ctrl+Alt+T` открывает Terminal, `Alt+F4` закрывает окно. Task Manager перечисляет и закрывает окна приложений; CPL3-проба остаётся синхронной, ограничена 5-секундным watchdog и прерывается `Ctrl+Alt+K` с клавиатуры (пока не является многозадачным менеджером kernel-процессов). Часы, ёлочка и системные показатели встроены в desktop/widgets. Для сглаживания шрифтов используются серые маски `stb_truetype` со смешиванием покрытия в линейном свете; градиенты и RGB565-обои используют упорядоченный dithering.

---

## `.cxe` — контейнер приложений C_OS

В проект добавлен формат CXE v2 и стандартно-библиотечная утилита для упаковки APK/EXE как wrapped-only контейнеров, а плоского i386-файла `.bin` — как нативной цели C_OS; утилита проверяет целостность и восстанавливает исходные байты, старые контейнеры v1 тоже читаются:

```bash
python3 tools/cxe.py convert MyApp.apk -o MyApp.cxe
python3 tools/cxe.py convert Setup.exe -o Setup.cxe --name "Setup"
python3 tools/cxe.py convert hello.bin -o hello.cxe --name "Hello native"
python3 tools/cxe.py inspect MyApp.cxe
python3 tools/cxe.py extract MyApp.cxe -o MyApp-restored.apk
make test
```

CXE хранит JSON-манифест и исходный файл с SHA-256; APK/EXE остаются wrapped-only и не переводятся в новый код, тогда как `.bin` явно объявляет плоскую native-i386 цель C_OS. Для запуска из Terminal есть `run-cxe file.cxe`: ядро проверяет CXE-заголовок, точные длины, SHA-256 и JSON-манифест, маршрутизирует только согласованный v2 `native-i386` пакет, а APK/EXE отклоняет как неисполняемые. `process_run_native` готовит отдельный page directory, копирует плоский i386-образ и стек в user pages и входит в CPL3; `int 0x80` поддерживает выход (`EAX=1`) и вывод в терминал (`EAX=4`, `EBX=1` stdout или `2` stderr, `ECX` buffer, `EDX` length до 64 KiB), неизвестные вызовы возвращают `-ENOSYS`. Образ запускается с entry offset 0; это не ELF-загрузчик и не Linux syscall ABI. SHA-256 проверяет целостность, но не издателя/подпись. In-memory VFS поддерживает бинарные blobs точного размера и сохраняет их в C_OSFS-снимках; Files не отправляет их в текстовый редактор и проверяет структуру/контрольные суммы CXE, если blob уже находится в VFS. CPL3-архитектурный boot-тест требует QEMU. `make test` проверяет только управление процессом на hosted-моках, а не настоящий переход привилегий или таблицы страниц. Для аппаратного smoke-теста добавлены `make process-boot-iso` и `make process-boot-test`; boot-suite содержит native-i386 CXE fixture для `sys_write`, выхода и отклонения повреждённого payload. Hosted paging-регрессия подтверждает, что при отображении кода по `0x40000000` соседняя `0x40001000` остаётся present supervisor-страницей, поэтому проба ожидает #PF error `5`. Это проверка логики таблиц страниц, не аппаратного CPL3-перехода. Попытка `make process-boot-iso` остановилась на отсутствующем `grub-mkrescue`; QEMU/xorriso в среде тоже не найдены, поэтому загрузка не проверена. В обеих архитектурных целях пока не включён NX/W^X, а страницы плоского образа доступны user-коду на запись и исполнение; это заготовка для разработки, не готовая безопасная песочница. Импорт файлов с хоста, USB или сети пока не реализован. Постоянные VFS-снимки поддерживаются в C_OSFS на ранее созданном томе, на установленном диске — в зарезервированной области 64 MiB после boot-образа, либо в небольшом полностью нулевом raw IDE-диске до 64 MiB для Live-сеанса. Полноценная установка на отдельный чистый диск выполняется графическим установщиком; разделы и совместимость с FAT/ext пока не поддерживаются. Для EXE есть kernel-side parser PE32 i386 и PE32+ AMD64 и статический materializer в буфер: он копирует секции, применяет HIGHLOW/DIR64 relocations для import-free образов и отклоняет malformed relocations/imports. Новый `process_run_pe32_console()` соединяет PE32 loader с i386 CPL3 runner, а терминальная команда `run-pe32 file.exe` запускает бинарный файл из VFS. Принимаются PE32/i386 Windows CUI-образы с материализованным размером до 1 MiB: без импортов либо с импортами только `KERNEL32.DLL!ExitProcess`; при запуске из терминала также разрешены `GetStdHandle` и `WriteFile`. Последние поддерживают только stdout/stderr, синхронную запись до 64 KiB и заданные C_OS ограничения; stdin, `OVERLAPPED`, `GetLastError`, Windows startup/CRT, файловый API и остальные Win32-функции отсутствуют. Bound/delay imports, ordinal и любые другие имена отвергаются. Entry point может вернуть статус в EAX или вызвать `ExitProcess` через 32-bit `stdcall` stub, который передаёт код в C_OS `int 0x80`. Hosted `make test-process` проверяет IAT resolution, безопасную проверку указателей и передачу вывода на моках, но не исполняет пользовательские инструкции; QEMU boot-suite теперь содержит synthetic PE32 для возврата, `ExitProcess` и `GetStdHandle`/`WriteFile`, печатающий `Hello PE32!`. В этой среде QEMU не установлен, поэтому исполнение CPL3 ещё не подтверждено. PE32+ AMD64 пока только валидируется/материализуется и не запускается; APK/DEX также не исполняются. Цель сборки по умолчанию `i386` оставляет ядро 32-битным. Отдельная экспериментальная `ARCH=x86_64` цель собирает 64-битное ядро; CPL3-заготовка рассчитана только на i386-совместимые payload в compatibility mode, native AMD64 process ABI не реализован. `make ARCH=x86_64 process-boot-test` запускает ту же аппаратную smoke suite для проверки этого compatibility-перехода в QEMU; GitHub Actions выполняет её отдельно. PE32+ materialization сама по себе не создаёт процесс и не запускает x64-код. Для APK добавлены ограниченный kernel-side in-memory ZIP/raw-DEFLATE reader и metadata reader для DEX 035–039. ZIP-парсер проверяет границы, безопасные имена и CRC, извлекает `stored`/`deflate` entries и читает UTF-8 binary AndroidManifest.xml (package, launcher activity, permissions). DEX-парсер проверяет header/map/index references и внутренние Adler-32/SHA-1 поля, позволяет читать MUTF-8 strings, class definitions и method IDs. Внутренние хэши DEX не заменяют подпись APK или проверку доверенного издателя; class-data и bytecode не разбираются, Android runtime не реализован, APK-код запускать нельзя. В C_OS нет общего Windows API/Wine, Android ART/Dalvik или интегрированного загрузчика приложений: PE32 CUI runner поддерживает только узкий импортный поднабор (`ExitProcess`, а терминальный `run-pe32` дополнительно — ограниченные `GetStdHandle`/`WriteFile`); обычные Windows EXE и любые APK запускать нельзя. Бинарная раскладка описана в [`docs/cxe-format.md`](docs/cxe-format.md); порядок работ по запуску нативных C_OS-приложений, Windows PE32 и Android APK — в [`docs/cxe-runtime-roadmap.md`](docs/cxe-runtime-roadmap.md). Отдельная оценка Linux-гостя для приложений уровня Chromium, его размера и требований к виртуализации — в [`docs/linux-app-runtime.md`](docs/linux-app-runtime.md).

---

## Виртуальная сеть и ограничения браузера

Ядро использует lwIP 2.2.1 в freestanding `NO_SYS=1` режиме и поддерживает PCI Intel E1000 (основной путь) и NE2000/RTL8029 (fallback). После DHCP стек обслуживает IPv4, ARP, DNS, ICMP, UDP и TCP; `make vectras-boot-test` проверяет выдачу DHCP и загрузку `http://example.com/` через DNS/TCP из гостя QEMU. Нативный браузер использует HTTP и HTTPS с проверкой сертификатов и показывает текст/ссылки из HTML; CSS и изображения не рендерятся, а JavaScript ограничен MJS sandbox без полноценного DOM. Эта QEMU-проверка не доказывает доступ в самом v86/Arena: там нужен сетевой relay, подключённый хостом эмулятора. HTTPS-клиент реализован, но отдельный TLS boot-smoke пока не выполняется.

**v86/Arena:** одного NE2000 недостаточно — хост v86 должен подключить сетевой relay, который выдаёт DHCP и проксирует Ethernet наружу. Для встроенного v86 это задаётся в его конфигурации, например:

```javascript
net_device: { relay_url: "wss://relay.widgetry.org/" }
```

Если Arena запускает v86 с backend `inbrowser` или вообще без `net_device.relay_url`, гостевая сеть не получит доступ в Интернет. Этот репозиторий содержит драйвер и сетевой стек, но не управляет конфигурацией эмулятора Arena.

**QEMU:** `make run` создаёт при отсутствии чистый 64 MiB `build/c_os-data.raw`, подключает его как IDE primary master и оставляет NE2000 на user-mode NAT. В C_OS терминал `storage` показывает состояние диска и C_OSFS generation. Для ручного запуска подключите отдельный raw-файл через `-drive file=c_os-data.raw,format=raw,if=ide,index=0` и сеть через `-netdev user,id=net0 -device ne2k_pci,netdev=net0`.

C_OSFS — небольшой собственный формат снимка VFS, не FAT/ext и не раздел: два чередующихся слота с CRC защищают предыдущий commit от незавершенной записи; максимум снимка — 8 MiB. Драйвер использует polling ATA PIO/LBA28 и legacy IDE-порты. Для Live-сеанса C_OSFS автоматически создаётся только на полностью нулевом raw-диске до 64 MiB; установщик отдельно записывает проверенный hybrid BIOS/UEFI boot-образ на полностью пустой диск от 128 MiB и резервирует область C_OSFS после него. Данные VFS, OOBE/locale и параметры темы сохраняются в этой области после холодного перезапуска. `make storage-boot-test` проверяет чтение/запись снимков; `make system-install-boot-test` устанавливает на временный чистый диск и проверяет загрузку обоих установленных ядер через BIOS и UEFI/OVMF. Подробности — в [`docs/storage.md`](docs/storage.md) и [`docs/system-install.md`](docs/system-install.md).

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
7. Автоматически устанавливает x86_64-вариант на временный полностью пустой диск 128 MiB, проверяет образ и загрузку обоих встроенных ядер через BIOS и UEFI/OVMF.
8. Создаёт Vectras Community ROM-пакет `build/c_os-vectras.cvbi` (конфигурация `rom-data.json`, загрузочный `c_os.iso` и пустой `c_os-data.img` размером 64 MiB).
9. Собирает отдельную x86_64-цель, проверяет Multiboot2, запускает headless QEMU smoke test до инициализации framebuffer и отдельную compatibility-mode CPL3 suite.
10. Загружает i386 ISO/ядро как **`c_os-1.0-i386-iso`**, `.cvbi` как **`c_os-1.0-vectras-cvbi`**, а x86_64 ISO/ядро как **`c_os-1.0-x86_64-iso`** на вкладку **Actions**.

---

## Локальная сборка и запуск

### Зависимости (Ubuntu / Debian)
```bash
sudo apt-get update
sudo apt-get install -y build-essential gcc-multilib g++-multilib binutils \
  grub-common grub-pc-bin grub-efi-amd64-bin xorriso mtools qemu-system-x86 ovmf
```

### Сборка ISO и запуск в QEMU (режим по умолчанию 1024×600×32)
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

x86_64 ISO использует Multiboot2 и `iso/boot/grub/grub-x86_64.cfg`. В GitHub Actions он проходит отдельную сборку и QEMU boot smoke test и публикуется артефактом `c_os-1.0-x86_64-iso`; i386, x86_64 и Vectras публикуются с меткой C_OS 1.0.

Для Vectras Community скачайте Actions-артефакт `c_os-1.0-vectras-cvbi`, извлеките из внешнего ZIP файл `c_os-vectras.cvbi` и импортируйте его через **Import ROM**. Это Vectras-пакет; отдельное тестирование его импорта и запуска на Android всё ещё требуется.

Ручной запуск с постоянным raw-диском:
```bash
truncate -s 64M c_os-data.raw   # нужно только для нового чистого диска
qemu-system-i386 -cdrom c_os.iso -m 256M -vga std \
  -drive file=c_os-data.raw,format=raw,if=ide,index=0 \
  -netdev user,id=net0 -device ne2k_pci,netdev=net0
```

Для сети в **VirtualBox** включите Adapter 1, выберите **NAT** и тип **Intel PRO/1000 MT Desktop (82540EM)**, а также проверьте, что отмечен пункт «Кабель подключён». Ядро использует уже включённый в репозиторий lwIP и драйвер Intel E1000 для этого адаптера; NE2000 сохранён для QEMU/Vectras. После старта C_OS получает адрес по DHCP. Эмулируемый VirtualBox PCnet пока не поддерживается.

`make test` запускает hosted ATA/VFS/C_OSFS, image-preparation и system-install safety tests. `make storage-boot-test` проверяет сохранение VFS-снимка через холодную перезагрузку; `make system-install-boot-test` устанавливает C_OS на временный 128 MiB нулевой raw IDE-диск, проверяет образ, отдельную область C_OSFS и загрузку обоих ядер через BIOS и UEFI/OVMF (нужны `grub-mkrescue`, `xorriso`, `qemu-system-x86_64` и OVMF). Установочный экран требует отдельный полностью пустой диск от 128 MiB; после успешного подтверждения он будет полностью заменён образом C_OS. Не выбирайте диск с нужными данными. Live ISO также можно подключить как CD/DVD в **VirtualBox** или **VMware**.
