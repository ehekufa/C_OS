# C_OS — минимальная Arch Linux Live-система с Ran

C_OS использует штатное ядро Arch Linux `x86_64`: собственное ядро здесь не требуется. Вместо тяжёлого рабочего стола система запускается прямо в текстовой консоли и содержит только базовый userspace, сеть, инструменты C/Ran и небольшой необязательный графический путь.

## Состав

- **Linux + Archiso**: BIOS через Syslinux и UEFI через systemd-boot; стандартные прошивки Linux и микрокод Intel/AMD.
- **Текстовая live-сессия**: systemd, Bash, временный пользователь `coslive`, shell-утилиты и парольный `sudo` только для live-сессии.
- **Ran/Singularity**: SDK версии `1.0.1-alpha.1`, зафиксированный на commit `712310006485b6a26e8d1139a9c709ea82e79707`. Компилятор генерирует C11; для `build` и `run` используется GCC.
- **C и графика**: Raylib `5.5.0`, собранная как небольшая shared-библиотека с X11/OpenGL 2.1 и без audio-модуля. `cos-gfx` запускает лёгкий C_OS Prism demo через Xorg без LXQt, GTK, оконного менеджера или композитора.
- **Сеть**: NetworkManager + iwd; настройка Wi-Fi — команда `nmtui`.

Raylib — именно графическая библиотека, а не рабочий стол. Основная сессия остаётся в терминале; окно нужно запускать отдельно командой `cos-gfx`. Raylib собрана для OpenGL 2.1, без аудио, а demo ограничен 30 кадрами/с и простыми 2D-фигурами. Mesa предоставляет OpenGL-драйверы, включая программный fallback; скорость всё равно зависит от драйвера и оборудования.

Ran поставляется вместе со стандартными библиотеками SDK и примером смешивания Ran/C: исходник `cos_prism.rn` задаёт цикл программы, а `cos_prism.c` вызывает Raylib через C ABI. У Ran также есть собственная программная `std:canvas`-библиотека для рисования в буфер; она не создаёт окон сама.

## Использование live-системы

```text
singularity --version
singularity --help
nmtui
cos-gfx
```

Исходники графического примера находятся в `/usr/share/c-os-live/ran/`, SDK — в `/opt/ran-sdk`, а `singularity` доступна в `PATH`. Для проверки своего проекта используйте `singularity check`, для нативной сборки — `singularity build` или `singularity run`; смешивание с C поддерживается через `--c-source`, `--c-include` и `--link-lib`.

Это **live-only** образ: изменения хранятся в RAM, установщика и записи на диск при загрузке нет. Временный `coslive` автоматически входит только в live-среду; не переносите правило passwordless sudo в установленную систему.

## Сборка

Сборка предназначена для Arch Linux. На машине-сборщике нужны Archiso, C11 toolchain и X11-заголовки для компиляции закреплённой Raylib:

```bash
sudo pacman -Syu --needed archiso base-devel cmake curl libx11 libxrandr libxinerama libxcursor libxi mesa
make test
sudo make verify-iso
```

Скрипт `tools/build_ran_live_overlay.sh` загружает Ran по зафиксированному commit, проверяет его версию, собирает relocatable SDK и Raylib, компилирует/проверяет C_OS demo в headless-режиме и добавляет результат в Archiso overlay. Готовый ISO появится в `out/`; `make verify-iso` дополнительно проверит BIOS/UEFI payloads, ядро, initramfs, squashfs и El Torito boot catalog. `make clean` удаляет ISO, временную сборку и сгенерированный Ran/Raylib overlay.

GitHub Actions выполняет ту же сборку в официальном Arch Linux userspace и публикует ISO artifact. Изменение размеров не предполагается «на глаз»: точный размер выводится после успешной сборки. Установочный образ и installer — отдельный будущий этап.

## Исторические исходники

Предыдущие каталоги `arch/`, `boot/`, `kernel/`, `gui/`, `third_party/`, `tests/` и связанные инструменты относятся к старому bare-metal прототипу. Они не используются новым профилем и не копируются в ISO.
