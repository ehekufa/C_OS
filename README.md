# C_OS — Bare-Metal x86 OS (Material You + Built-in Mozilla Firefox)

Самостоятельная 32-битная x86 операционная система с графической оболочкой в стиле **Android Material Design 3 («Material You»)**, настоящим векторным рендерингом **Full HD `1920×1080×32`** и встроенным браузером **Mozilla Firefox**, написанная **полностью с нуля без ядра Linux и без стандартной библиотеки (`-ffreestanding -nostdlib`)** на чистых **x86 Assembly, C11 и C++17**. Графическая платформа использует upstream **LVGL v9.6.0** (`LV_USE_DRAW_SW` + `LV_USE_TINY_TTF`) и **PlutoVG v1.3.3**.

Загрузочный образ `c_os.iso` (GRUB2 Multiboot1/Multiboot2 с быстрым графическим экраном загрузки ~0.8 с) автоматически собирается и проверяется в **GitHub Actions** (`.github/workflows/build-iso.yml`).

---

## Стек и архитектура

| Уровень | Язык | Компоненты |
|---|---|---|
| **Загрузка и низкий уровень (`boot/*.S`)** | Чистый x86 Assembly (Intel syntax) | Dual-header **Multiboot 1 + Multiboot 2** с запросом линейного фреймбуфера **Full HD `1920×1080×32`**, встраивание векторных шрифтов `.ttf` (`Ubuntu-Regular`, `Ubuntu-Medium`, `UbuntuMono-Regular`), инициализация `GDT`, `IDT`, `ISR 0..31`, `IRQ 0..15`, `CPUID` и быстрые блочные операции `rep movsd` / `rep stosd`. |
| **Ядро и драйверы (`kernel/`)** | Freestanding C11 | Контроллер прерываний **8259A PIC**, таймер **PIT 8254 (1000 Гц)**, часы **CMOS RTC**, сканер **PCI (`0xCF8`/`0xCFC`)**, прямой аппаратный драйвер **Bochs/QEMU/VirtualBox BGA (`0x01CE`/`0x01CF`)** с переключением в **`1920×1080×32`** (и авто-откатом на `1600×900` / `1280×720` / Multiboot LFB), драйверы **PS/2 клавиатуры** и **PS/2 IntelliMouse**, динамический аллокатор кучи ядра до **96 МБ**, иерархическая **VFS** в ОЗУ (`/home/user/index.html`, `/etc`, `/Trash`). |
| **Векторный движок и оболочка (`gui/`, `third_party/`)** | Freestanding C11/C++17 | Upstream **LVGL v9.6.0** с программным `LV_USE_DRAW_SW` и **TinyTTF** (`LV_USE_TINY_TTF`), Ubuntu TrueType шрифты с fallback-символами, частичное обновление Full HD дисплея; **PlutoVG v1.3.3** — W3C SVG path/arc parser, градиенты и сглаженный FreeType `ftgrays` rasterizer; оболочка **Android Material You** (8 цветовых палитр Seed, Light/Dark Mode). |

---

## Встроенные нативные C++ приложения

1. **My App (Android Material Design 3 Showcase)** — демонстрационное приложение Material You с интерактивными чипами, кнопками `Filled` / `Tonal` / `Outlined`, переключателями темы, полем ввода, контактами, FAB, Snackbar и навигацией.
2. **Mozilla Firefox (Встроенный векторный браузер)** — многовкладочный интерфейс Proton (до 5 вкладок `+`/`×`), история `Назад`/`Вперёд`/`Обновить`/`Домой`, адресная и поисковая строка **AwesomeBar** с защитой от трекеров и закладками, стартовая страница `about:home` с векторным логотипом Firefox Quantum, рендерер живых HTML-файлов из VFS (`file:///home/user/index.html`), интерактивные настройки `about:config` и диагностика ОС `about:support`.
3. **Settings (Настройки системы)** — смена палитр Material You, 11 процедурных обоев, светлая/тёмная тема, звук, питание ACPI (`Reboot` / `Power Off`), язык (`Русский` / `English`).
4. **Files (Файловый менеджер)**, **Terminal (`Ctrl+Alt+T`)**, **Text Editor** (редактирование `/home/user/index.html` и текстовых файлов в VFS), **System Monitor**, **App Store** и **Amberol Music Synth**.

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
qemu-system-i386 -cdrom c_os.iso -m 256M -vga std
```

Образ `c_os.iso` также можно подключить как CD/DVD в **VirtualBox** (видеоконтроллер `VBoxVGA` / `VMSVGA`, видеопамять ≥ 16 МБ, ОЗУ ≥ 256 МБ) или **VMware**, либо записать на флешку для загрузки на x86 ПК.
