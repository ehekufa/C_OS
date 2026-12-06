# C_OS — Arch Linux для x86_64

C_OS переходит с прежнего bare-metal прототипа на **настоящий Arch Linux**. Ядро и драйверы теперь поставляет Arch; собственное ядро C_OS больше не является основой продукта. Первый этап — минимальный live-образ на **Archiso** с готовым лёгким рабочим столом **LXQt** и оформлением C_OS.

## Статус

- [x] Профиль Archiso для x86_64 с загрузкой BIOS и UEFI.
- [x] Базовый live desktop: LXQt, Openbox, SDDM, NetworkManager, PipeWire.
- [x] Оформление C_OS Prism, русский/английский переключатель клавиатуры (`Alt` + `Shift`).
- [ ] Сборка и проверка ISO на Arch Linux/в CI — конфигурация готова, но в текущем Debian workspace `mkarchiso` отсутствует.
- [ ] Отдельный установочный образ и безопасный установщик C_OS — следующий этап; **текущий ISO пока live-only**, он не устанавливает систему на диск.

## Состав live-системы

| Компонент | Выбор |
|---|---|
| Архитектура и ядро | Arch Linux `x86_64`, стандартное ядро `linux`, прошивки Linux и микрокод Intel/AMD |
| Сборка загрузочного носителя | Archiso, BIOS через Syslinux и UEFI через systemd-boot |
| Рабочий стол | LXQt + Openbox; SDDM запускает временную live-сессию |
| Сеть | NetworkManager + iwd; собственный лёгкий ярлык C_OS открывает `nmtui` без GTK network tray applet |
| Звук | PipeWire, ALSA и pavucontrol-qt |
| Файловые системы/съёмные носители | Arch base, UDisks2 и GVfs |
| Оформление C_OS | LXQt Prism theme, обои C_OS из палитры старого GUI, компактный DejaVu Sans и иконки Breeze |

В live-образ входит только список пакетов из [`profiles/cos-live/packages.x86_64`](profiles/cos-live/packages.x86_64); прежнее bare-metal ядро, GUI и bundled third-party библиотеки туда не копируются. Их исходники пока оставлены в репозитории как архив перехода, но новый Makefile и ISO-профиль от них не зависят.

Чтобы не раздувать образ, убраны GTK network applet, GVfs, emoji-font pack и отдельные ALSA CLI utilities: сеть открывается собственным ярлыком C_OS через `nmtui`/iwd, а USB-носители обслуживает UDisks2. Системный пакет прошивок оставлен широким ради запуска на разных x86_64 ПК и ноутбуках.

### Live-пользователь

Система автоматически входит в LXQt под временным пользователем `coslive` (UID/GID 1000), которого создаёт `cos-live-setup.service` перед запуском SDDM. Пароль учётной записи заблокирован; у группы `wheel` есть `sudo` без пароля **только в live-среде**. Изменения хранятся в RAM и теряются при выключении, если пользователь отдельно не подключил постоянное хранилище. Не переносите этот sudoers-файл в установленную систему.

## Сборка

Archiso официально предназначен для сборки на Arch Linux. В Arch установите инструменты и проверьте профиль:

```bash
sudo pacman -Syu --needed archiso make python
make validate
sudo make iso
```

Итоговый ISO появится в `out/` и будет называться примерно `c-os-live-<YYYY.MM.DD>-x86_64.iso`. Для чистой пересборки:

```bash
sudo make clean
sudo make iso
```

`make validate` не требует Arch Linux и проверяет структуру профиля, Archiso initramfs hooks, boot-конфиги, состав пакетов, live-пользователя и desktop-оформление. `make verify-iso` дополнительно проверяет готовый образ: El Torito boot catalog, BIOS/UEFI загрузчики, ядро, initramfs и squashfs rootfs. GitHub Actions выполняет эти проверки в Arch Linux контейнере и публикует ISO как workflow artifact. Эта проверка структуры не заменяет визуальный запуск LXQt в QEMU или на реальном ПК.

Пример запуска ISO в QEMU:

```bash
iso="$(find out -maxdepth 1 -name 'c-os-live-*-x86_64.iso' -print -quit)"
qemu-system-x86_64 -m 3072 -vga std -boot order=d -cdrom "$iso"
```

## Следующий этап: установка

Установочный путь намеренно не маскируется под готовый. До выпуска installer-образа нужно определить модель установки и добавить отдельный профиль/процесс, который устанавливает именно C_OS: безопасный выбор целевого диска и разметки, загрузчик, локаль, LXQt и оформление. Пока что есть только Archiso live-профиль; запуск стандартного Arch Linux installer не является установкой C_OS.

## Исторические исходники

Предыдущие каталоги `arch/`, `boot/`, `kernel/`, `gui/`, `third_party/`, `tests/` и связанные инструменты сохранены в Git на время перехода. Они не используются новыми целями сборки и не включаются в ISO; их удаление/перенос в архив можно сделать отдельным согласованным cleanup после проверки Archiso-профиля.
