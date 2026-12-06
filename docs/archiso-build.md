# Archiso-профиль C_OS

Первый продукт миграции — `profiles/cos-live`: один гибридный x86_64 live ISO для BIOS и UEFI. `profiledef.sh` задаёт метаданные и boot modes; `packages.x86_64` — минимальную систему; `airootfs/` содержит только overlay-файлы C_OS; `syslinux/` и `efiboot/` — меню загрузки. Профиль основан на формате Archiso, а не на собственном bootloader/kernel.

## Live-session

- `mkinitcpio.conf.d/archiso.conf` включает Archiso initramfs hooks; без него ISO не сможет смонтировать live rootfs.
- `cos-live-setup.service` запускает `systemd-sysusers` перед SDDM, создаёт временного `coslive` (UID/GID 1000), а SDDM автоматически открывает `lxqt.desktop`.
- `wheel` имеет passwordless sudo только внутри live-образа. Аккаунт не должен переноситься в будущую установку.
- `NetworkManager.service`, `iwd.service` и `sddm.service` включены ссылками в overlay; `default.target` направлен на `graphical.target`.
- Вместо GTK `network-manager-applet` используется ярлык C_OS, открывающий `nmtui` в QTerminal; Wi-Fi обслуживает iwd.
- `pacman-init.service` готовит временный Pacman keyring; `systemd-timesyncd` и `systemd-time-wait-sync` включены для корректной проверки подписей при доступной сети.
- PCManFM-Qt использует SVG-обои C_OS Prism; LXQt panel/runner/config получают отдельную тему `C_OS`.
- Xorg получает раскладки `us,ru` с переключением `Alt` + `Shift`; locale остаётся `C.UTF-8`, чтобы не заявлять сгенерированную локаль, которой нет в live rootfs.
- Pacman mirror hooks нужны во время Archiso build и удаляются из готового rootfs по шаблону Archiso.

## Команды

```bash
make validate
make clean
sudo make iso
```

`make iso` вызывает `mkarchiso -v -w build/archiso -o out profiles/cos-live`. `make verify-iso` после сборки перечисляет ISO через `bsdtar` и проверяет El Torito boot catalog через `xorriso`. Для локального runtime-теста установите QEMU отдельно и запустите ISO командой из README. CI использует `archlinux:base-devel`, устанавливает `archiso`, `libarchive` и `xorriso`, проверяет ISO и сохраняет его как artifact.

## Не входит в текущий этап

Профиль пока не содержит установщика, разметки/форматирования дисков, сохранения live-сессии, дополнительного браузера или прежнего bare-metal программного стека. Не создавайте target-диск автоматически: будущий installer должен явно показать выбранный диск, предупреждать о потере данных и требовать подтверждения перед записью.
