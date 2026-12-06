# Минимальный Archiso-профиль C_OS

`profiles/cos-live` собирает гибридный live ISO для x86_64 с BIOS/Syslinux и UEFI/systemd-boot. В образ входит штатное ядро Arch Linux, Archiso initramfs и небольшой userspace; это не собственное ядро C_OS и не установщик.

## Состав и live-сессия

- При загрузке открывается tty1 с временным пользователем `coslive`; LXQt, SDDM, GTK и оконный менеджер не устанавливаются.
- `cos-live-setup.service` запускает `systemd-sysusers` до autologin getty. Passwordless sudo действует только для ephemeral live-user.
- NetworkManager + iwd включены ссылками в overlay; Wi-Fi настраивается командой `nmtui`.
- `mkinitcpio.conf.d/archiso.conf` содержит Archiso hooks; `pacman-init.service` и временный keyring позволяют Pacman работать в live-среде.
- Пользовательский SDK Ran/Singularity и Raylib готовятся скриптом `tools/build_ran_live_overlay.sh`. Версии Ran, Raylib и graphics backend зафиксированы в `profiles/cos-live/ran-stack.lock`.
- Ran компилирует в C11. GCC оставлен в образе для `singularity run/build` и C FFI.
- Raylib собирается как shared library, X11-only, OpenGL 2.1, audio выключен. `cos-gfx` запускает минимальную Xorg-сессию только на время C_OS Prism demo; desktop shell не запускается.
- Xorg получает клавиатуру `us,ru` с переключением `Alt` + `Shift`; locale остаётся `C.UTF-8`.
- Mirror hooks применяются во время сборки Archiso и удаляются из итоговой rootfs стандартным механизмом профиля.

## Подготовка и команды

На Arch Linux установите сборочные зависимости:

```bash
sudo pacman -Syu --needed archiso base-devel cmake curl libx11 libxrandr libxinerama libxcursor libxi mesa
make test
sudo make validate
sudo make verify-iso
```

`make iso` сперва загружает pinned Ran source archive, проверяет `RAN_VERSION`, строит SDK, Raylib и C_OS/Ran demo, затем вызывает `mkarchiso`. Требуются X11 development headers для сборки Raylib. `make verify-iso` проверяет BIOS/UEFI loaders, kernel/initramfs/squashfs и El Torito catalog; workflow также печатает точный размер файла в байтах.

```bash
make clean
```

Очистка удаляет промежуточную сборку, сгенерированный SDK/Raylib overlay и локальный ISO. В CI исходники Ran загружаются из GitHub по commit SHA из `ran-stack.lock`, а итоговый ISO загружается как artifact.

## Вне текущего этапа

ISO не устанавливает систему, не размечает диски и не сохраняет live-сессию. В профиле нет обычного desktop environment; Raylib demo — отдельное графическое окно, а не замена compositor/оконного менеджера. Старый bare-metal GUI/ядро не используются.
