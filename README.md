# C_OS — Bare-Metal x86 OS (Windows-inspired Desktop + Built-in Browser)

Самостоятельная 32-битная x86 операционная система с нативным графическим потоком **установщик → загрузка → OOBE → рабочий стол в стиле Windows 11**: выбор языка, условия предварительной версии, Live/RAM-режима, региона, раскладки и имени профиля; затем обои, ярлыки, центрированная панель задач и меню «Пуск». Встроенные приложения сохраняют свои Material You-компоненты; доступны файловый менеджер, настройки, терминал и браузер C_OS. Система написана без ядра Linux и стандартной библиотеки (`-ffreestanding -nostdlib`) на x86 Assembly, C11 и C++17; графическая платформа использует upstream **LVGL v9.6.0** (`LV_USE_DRAW_SW` + `LV_USE_TINY_TTF`) и **PlutoVG v1.3.3**.

**Важно:** это пока демонстрационный Live-установщик. В текущем образе нет драйвера ATA/SATA, поэтому установка на физический/виртуальный диск и сохранение настроек после перезагрузки не выполняются; выбранные параметры сохраняются только в VFS в оперативной памяти текущего запуска.

Загрузочный образ `c_os.iso` (GRUB2 Multiboot1/Multiboot2 с быстрым графическим экраном загрузки ~0.8 с) автоматически собирается и проверяется в **GitHub Actions** (`.github/workflows/build-iso.yml`).

---

## Стек и архитектура

| Уровень | Язык | Компоненты |
|---|---|---|
| **Загрузка и низкий уровень (`boot/*.S`)** | Чистый x86 Assembly (Intel syntax) | Dual-header **Multiboot 1 + Multiboot 2** с запросом линейного фреймбуфера **Full HD `1920×1080×32`**, встраивание векторных шрифтов `.ttf` (`Ubuntu-Regular`, `Ubuntu-Medium`, `UbuntuMono-Regular`), инициализация `GDT`, `IDT`, `ISR 0..31`, `IRQ 0..15`, `CPUID` и быстрые блочные операции `rep movsd` / `rep stosd`. |
| **Ядро и драйверы (`kernel/`)** | Freestanding C11 | Контроллер прерываний **8259A PIC**, таймер **PIT 8254 (1000 Гц)**, часы **CMOS RTC**, сканер **PCI (`0xCF8`/`0xCFC`)**, прямой аппаратный драйвер **Bochs/QEMU/VirtualBox BGA (`0x01CE`/`0x01CF`)** с переключением в **`1920×1080×32`** (и авто-откатом на `1600×900` / `1280×720` / Multiboot LFB), драйверы **PS/2 клавиатуры** и **PS/2 IntelliMouse**, динамический аллокатор кучи ядра до **96 МБ**, иерархическая **VFS** в ОЗУ (`/home/user/index.html`, `/etc`, `/Trash`). |
| **Сеть (`kernel/drivers/ne2k.c`, lwIP 2.2.1)** | Freestanding C11 | Драйвер PCI **NE2000/RTL8029**, Ethernet + IPv4, ARP, DHCP, DNS, ICMP, UDP и TCP; сетевой опрос без потоков через главный цикл ОС. Для доступа наружу эмулятору нужен настроенный v86 relay или QEMU user-net. |
| **Векторный движок и оболочка (`gui/`, `third_party/`)** | Freestanding C11/C++17 | Upstream **LVGL v9.6.0** с программным `LV_USE_DRAW_SW` и **TinyTTF** (`LV_USE_TINY_TTF`), Ubuntu TrueType шрифты с fallback-символами, частичное обновление Full HD дисплея; **PlutoVG v1.3.3** — W3C SVG path/arc parser, градиенты и сглаженный FreeType `ftgrays` rasterizer; интерактивный Live-установщик/OOBE и оболочка в стиле **Windows 11**; встроенные приложения сохраняют компоненты **Material You** (8 палитр Seed, Light/Dark Mode). |

---

## Встроенные нативные C++ приложения

1. **My App (Android Material Design 3 Showcase)** — демонстрационное приложение Material You с интерактивными чипами, кнопками `Filled` / `Tonal` / `Outlined`, переключателями темы, полем ввода, контактами, FAB, Snackbar и навигацией.
2. **Mozilla Firefox (браузер C_OS)** — многовкладочный интерфейс Proton (до 5 вкладок `+`/`×`), история `Назад`/`Вперёд`/`Обновить`/`Домой`, адресная строка, закладки и `about:home`. Для удалённых страниц подключён асинхронный HTTP/HTTPS-клиент с TLS-проверкой сертификатов по встроенному CA bundle, редиректами и chunked-ответами. Встроенный HTML-рендерер строит прокручиваемую страницу, применяет ограниченное подмножество CSS и загружает PNG/JPEG; MJS выполняет inline и внешние скрипты в ограниченной среде (до 8 КиБ исходника и 50 000 инструкций на запуск). Это лёгкий совместимый поднабор, а не полноценная реализация Firefox/DOM/CSS; сложные современные сайты могут отображаться неполно. `about:support` показывает состояние виртуальной сети.
3. **Settings (Настройки системы)** — смена палитр Material You, 11 процедурных обоев, светлая/тёмная тема, звук, питание ACPI (`Reboot` / `Power Off`), язык (`Русский` / `English`).
4. **Files (Файловый менеджер)**, **Terminal (`Ctrl+Alt+T`)**, **Text Editor** (редактирование `/home/user/index.html` и текстовых файлов в VFS), **System Monitor**, **App Store** и **Amberol Music Synth**.

---

## Виртуальная сеть и ограничения браузера

Ядро автоматически ищет PCI-адаптер NE2000, который эмулирует v86, запускает DHCP и обслуживает Ethernet-пакеты через lwIP. При наличии шлюза это даёт гостю IPv4/DNS/TCP. Браузер теперь может обращаться к HTTP и HTTPS, выполнять безопасный ограниченный поднабор JavaScript, загружать стили/картинки и отображать структуру HTML. Рендеринг CSS/HTML остаётся облегчённым; не поддерживаются полноценный DOM, layout engine, SVG/WebP и многие современные возможности сайта. TLS, relay и сетевой обмен в самом v86/Arena пока требуют runtime-проверки; без relay и DHCP внешний доступ не появится.

**v86/Arena:** одного NE2000 недостаточно — хост v86 должен подключить сетевой relay, который выдаёт DHCP и проксирует Ethernet наружу. Для встроенного v86 это задаётся в его конфигурации, например:

```javascript
net_device: { relay_url: "wss://relay.widgetry.org/" }
```

Если Arena запускает v86 с backend `inbrowser` или вообще без `net_device.relay_url`, гостевая сеть не получит доступ в Интернет. Этот репозиторий содержит драйвер и сетевой стек, но не управляет конфигурацией эмулятора Arena.

**QEMU:** `make run` подключает `ne2k_pci` к встроенному user-mode NAT QEMU. Для ручного запуска добавьте `-netdev user,id=net0 -device ne2k_pci,netdev=net0`.

---

## Получение готового ISO из GitHub Actions

При каждом `push` или `pull_request` workflow **Build Bootable C_OS ISO** автоматически:
1. Собирает `build/kernel.elf` и загрузочный `c_os.iso` через `grub-mkrescue`.
2. Проверяет заголовки `Multiboot1` и `Multiboot2` утилитой `grub-file`.
3. Выполняет smoke-тест загрузки ISO в `qemu-system-i386`.
4. Публикует артефакт **`c_os-25.10-questing-quokka-x86-iso`** на вкладке **Actions** репозитория.

---

## Локальная сборка и запуск

### Зависимости (Ubuntu / Debian)
```bash
sudo apt-get update
sudo apt-get install -y build-essential gcc-multilib g++-multilib binutils \
  grub-common grub-pc-bin grub-efi-amd64-bin xorriso mtools qemu-system-x86
```

### Сборка ISO и запуск в QEMU (Full HD 1920×1080×32)
```bash
make iso
qemu-system-i386 -cdrom c_os.iso -m 256M -vga std \
  -netdev user,id=net0 -device ne2k_pci,netdev=net0
```

Образ `c_os.iso` также можно подключить как CD/DVD в **VirtualBox** (видеоконтроллер `VBoxVGA` / `VMSVGA`, видеопамять ≥ 16 МБ, ОЗУ ≥ 256 МБ) или **VMware**, либо записать на флешку для загрузки на x86 ПК.
