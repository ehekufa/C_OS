# C_OS 25.10 «Questing Quokka» — Bare-Metal GNOME/Ubuntu OS

Самостоятельная 32-битная x86 операционная система с графическим окружением в стиле **GNOME 49 / Ubuntu 25.10 (Questing Quokka)**, написанная **полностью с нуля без ядра Linux и без стандартной библиотеки (`-ffreestanding -nostdlib`)** на чистых **x86 Assembly, C11 и C++17**.

Загрузочный образ `c_os.iso` (GRUB2 Multiboot1/Multiboot2) автоматически собирается и проверяется в **GitHub Actions** (`.github/workflows/build-iso.yml`).

---

## Стек и архитектура

| Уровень | Язык | Компоненты |
|---|---|---|
| **Загрузка и низкий уровень (`boot/*.S`)** | Чистый x86 Assembly (Intel syntax) | Dual-header **Multiboot 1 + Multiboot 2** с запросом линейного фреймбуфера `1280×720×32`, инициализация стека и FPU, загрузка `GDT` (`lgdt`), `IDT` (`lidt`), обработчики исключений процессора `ISR 0..31` и аппаратных прерываний `IRQ 0..15`, обёртки `CPUID` и быстрые блочные операции `rep movsd` / `rep stosd`. |
| **Ядро и драйверы (`kernel/`)** | Freestanding C11 | Перепрограммирование контроллера прерываний **8259A PIC**, системный таймер **PIT 8254 (1000 Гц)**, часы реального времени **CMOS RTC**, сканер шины **PCI (`0xCF8`/`0xCFC`)**, графический драйвер **VESA VBE LFB + Bochs/QEMU/VirtualBox BGA (`0x01CE`/`0x01CF`)**, драйверы **PS/2 клавиатуры (`IRQ1`)** и **PS/2 IntelliMouse с колёсиком (`IRQ12`)**, синтезатор звука **PC Speaker**, аллокатор кучи ядра на **48 МБ** с коалесценцией блоков, иерархическая **VFS** в ОЗУ (`/home/user`, `/home/user/Pingvinus`, `/etc`, `/Trash`). |
| **Оконный композитор и GNOME Shell (`gui/`)** | Freestanding C++17 | Двухбуферный 32-битный ARGB-композитор с антиалиасингом скруглённых углов, мягкими тенями и быстрым dirty-rect обновлением курсора; верхняя панель **GNOME Top Bar** (переключатель рабочих столов, календарь CMOS, меню **Quick Settings**); левая панель **Ubuntu Dock**; процедурные топографические обои **Questing Quokka** (11 тем оформления, Yaru Light / Dark и 8 акцентных цветов Ubuntu, переключение языка интерфейса `English / Русский`). |

---

## Встроенные нативные C++ приложения

1. **Settings (Настройки GNOME / Libadwaita)** — открываются по умолчанию на вкладке **Appearance**: мгновенная смена любых из 11 обоев рабочего стола, переключение светлой/тёмной темы (`Light` / `Dark`), выбор акцентного цвета Ubuntu, управление звуком, питанием ACPI (`Reboot` / `Power Off`), рабочими столами, скоростью мыши, языком (`English` / `Русский`) и просмотр сведений об оборудовании (`About System`).
2. **Files (Файловый менеджер GNOME Nautilus)** — навигация по VFS (`Home`, `Pingvinus`, `Documents`, `Music`, `/etc`, `Trash`), создание папок и текстовых файлов, удаление в корзину правым кликом.
3. **Terminal (GNOME Terminal)** — интерактивная оболочка (`Ctrl+Alt+T`) с командами: `help`, `neofetch`, `uname`, `cpuinfo`, `lspci`, `free`, `irq`, `ps`, `ls`, `cd`, `pwd`, `cat`, `mkdir`, `touch`, `rm`, `date`, `uptime`, `calc`, `theme`, `wallpaper`, `beep`, `clear`, `reboot`, `poweroff`.
4. **Text Editor (Текстовый редактор)** — редактирование и сохранение файлов напрямую в VFS (`Ctrl+S` / кнопка `Save`).
5. **System Monitor (Системный монитор)** — график активности CPU в реальном времени, использование кучи ядра, счётчики аппаратных IRQ и таблица PCI-устройств.
6. **Ubuntu App Center**, **GNOME Web (документация ОС)** и **Amberol Music Synth (чиптюн-синтезатор через PIT Channel 2)**.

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

### Сборка ISO и запуск в QEMU
```bash
make iso
qemu-system-i386 -cdrom c_os.iso -m 256M -vga std
```

Образ `c_os.iso` также можно подключить как CD/DVD в **VirtualBox** (видеоконтроллер `VBoxVGA` / `VMSVGA`, ОЗУ ≥ 128 МБ) или **VMware**, либо записать на флешку для загрузки на x86 ПК.
