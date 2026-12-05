# Профиль C_OS для Vectras VM

[Vectras VM Community](https://github.com/xoureldeen/Vectras-VM-Android) — приложение на базе QEMU. Этот профиль рассчитан на эмулируемый **32-bit x86 PC** и на возможности, которые реально использует ядро C_OS; отдельные версии Vectras/QEMU могут показывать настройки под другими именами или не давать их менять. В Community VM creator доступны machine i440FX (`pc`), CPU `qemu32`, Standard VGA и PS/2 keyboard/mouse.

## Рекомендуемый профиль

| Параметр | Значение | Зачем |
|---|---|---|
| Guest architecture | `i386` / `x86` (32-bit) | Ядро собрано как Multiboot x86 protected-mode, не x86-64. |
| Machine | `pc` / i440FX, legacy BIOS | Нужны обычные PCI, PIC/PIT, 8042 PS/2 и legacy IDE. Не выбирать `q35`/UEFI как первый вариант. |
| Firmware | SeaBIOS / BIOS, не UEFI | ISO загружается через GRUB BIOS и Multiboot1/2. |
| CPU | 1 vCPU, `qemu32` или стандартный i386 CPU с PSE | Упрощает эмуляцию; ядро и GUI однопоточные. Не задавать host-only CPU model. |
| RAM | **256 MiB в CVBI-профиле**; 512 MiB — если на Android-устройстве достаточно свободной памяти | Ядро ограничивает heap 96 MiB; 256 MiB достаточно для первого запуска и оставляет больше RAM хосту и QEMU. |
| Video | **Standard VGA** (в редакторе Vectras — Standard VGA; QEMU equivalent `-vga std`) с VBE/Bochs DISPI и linear framebuffer | Драйвер знает VGA VBE и BGA-порты `0x01CE/0x01CF`; `virtio-vga`, QXL и 3D GPU не являются целевыми устройствами. |
| Display mode | `1280×720×32`, затем `1024×768×32` / `1024×600×32` | Эти режимы запрашиваются GRUB; драйвер BGA предпочитает 1280×720 вместо принудительного Full HD. |
| Keyboard / pointer | PS/2 keyboard и PS/2 mouse (IntelliMouse wheel, если доступен) | Ввод ОС подключён к legacy 8042 IRQ1/IRQ12. Не использовать USB tablet как единственное устройство указателя. |
| Vectras Community ROM package | `build/c_os-vectras.cvbi` из Actions artifact `c_os-25.10-questing-quokka-vectras-cvbi` | `.cvbi` содержит `rom-data.json`, ISO как CD/DVD и новый пустой 64 MiB IDE data disk; импортировать нужно `.cvbi`, не ISO напрямую. |
| QEMU CI boot media | `c_os.iso` как IDE CD/DVD в headless smoke test | Это подтверждает QEMU-загрузку; импорт и запуск `.cvbi` внутри Android-приложения отдельно не проверялись. |
| Data disk | Отдельный raw IDE primary-master, максимум 64 MiB для автоинициализации нового диска | ATA-драйвер использует polling PIO/LBA28; virtio/SATA/AHCI/NVMe не поддерживаются. |
| Network (optional) | NE2000/RTL8029 PCI, user-mode NAT | Только этот legacy Ethernet-профиль подключён к сетевому драйверу; наличие relay/NAT зависит от сборки QEMU и настроек Vectras. |

Таблица описывает предполагаемое эмулируемое железо; загрузочный `.cvbi` генерируется отдельно. Скачайте `c_os-25.10-questing-quokka-vectras-cvbi` из Actions, распакуйте внешний GitHub ZIP и импортируйте `c_os-vectras.cvbi` через **Import ROM** в Vectras Community. Внутри `.cvbi` лежат `rom-data.json`, `c_os.iso` (он настроен как загрузочный CD/DVD) и новый пустой `c_os-data.img` на 64 MiB для C_OSFS. То есть Vectras получает `.cvbi`, а ISO не открывается как самостоятельный файл VM. Для аппаратной конфигурации используются **i386/x86**, **i440FX/pc**, **qemu32**, 1 core, **Default BIOS**, **Standard VGA**, **PS/2** и 256 MiB RAM; UEFI, virtio-диск и 3D-ускорение отключены. При достаточном запасе памяти хоста можно выбрать 512 MiB. Не заменяйте вложенный пустой диск своим диском с нужными данными: C_OS может инициализировать только полностью нулевой raw-диск до 64 MiB.

После первого OOBE C_OS сохраняет маркер завершения настройки в C_OSFS. При следующей загрузке с тем же постоянным IDE-диском экраны setup/OOBE пропускаются и запускается рабочий стол; без доступного постоянного диска настройки находятся только в RAM и будут показаны снова. Это Live-сборка: ядро по-прежнему загружается с ISO, разделы не создаются и полноценной установки ОС на HDD сейчас нет. ISO нужно оставить подключённым как загрузочный CD/DVD.

### Нажатия с сенсорного экрана Android

Режим ввода — настройка приложения Vectras, она не задаётся внутри `.cvbi`. В режиме **Trackpad** одиночный тап отправляет клик в текущую позицию указателя, а не в точку касания; сначала перетащите указатель жестом, затем коснитесь нужного элемента. На страницах setup/OOBE курсор показывается при перемещении по карточке. Для нажатия прямо в точку касания откройте настройки Vectras **Pointer → Touchscreen input mode** и выберите **Simulated touchscreen**. Режим **Direct touch** передаёт сырые touch-события; C_OS их не принимает, так как указатель ОС реализован через PS/2 мышь. Если пункты меню называются иначе, ищите параметр выбора режима сенсорного ввода в настройках Vectras.

## Эквивалентный QEMU-запуск

Соберите ISO на машине, где установлены `grub-mkrescue` и `xorriso`:

```sh
make iso
truncate -s 64M c_os-data.raw  # только для нового пустого диска
qemu-system-i386 \
  -machine pc -cpu qemu32 -smp 1 -m 384M \
  -vga std -boot order=d \
  -cdrom c_os.iso \
  -drive file=c_os-data.raw,format=raw,if=ide,index=0
```

Пример выше предназначен только для обычного QEMU и не подтверждает возможность импорта ISO в Vectras. Сеть для этого базового QEMU-теста не нужна. Если в Vectras после выбора поддерживаемого загрузочного формата доступны custom QEMU arguments, optional NIC для сетевого стека C_OS — `-netdev user,id=net0 -device ne2k_pci,netdev=net0`.

## Графический путь и fallback

Нативный `light_renderer` рисует непосредственно в линейный framebuffer с учётом pitch и поддерживает 24- и 32-bpp режимы. Dirty-region перерисовка ограничивает работу изменившимися областями без отдельного промежуточного частичного буфера. UI содержит панель задач, меню «Пуск», окна и светлую/тёмную темы; ввод продолжает поступать от существующих PS/2-драйверов. Текущий активный путь рабочего стола и приложений не использует LVGL или PlutoVG.

Профиль и нативный рендерер уменьшают типичную нагрузку и требования к графической памяти, но сами по себе **не подтверждают** запуск C_OS в Vectras на конкретном Android-устройстве. Даже при импорте `.cvbi` нужно проверить картинку, PS/2-ввод, установщик/OOBE, рабочий стол и сохранение данных в используемой версии приложения.

## Статус проверки

Профиль выведен из требований драйверов C_OS и доступных опций Community VM creator. `make check-vectras-profile` проверяет ELF32/i386, контрольные суммы Multiboot1/2, запрос 1280×720×32 и режимы GRUB; это только статическая проверка. Hosted workflow собирает `.cvbi` и отдельно успешно проверяет вложенный ISO в headless QEMU, включая CPL3 и ATA/storage smoke tests. Это подтверждает формат архива статически и запуск в QEMU, но не импорт/загрузку в самом Android-приложении Vectras. Для полноценного подтверждения нужно импортировать `.cvbi` в Vectras Community и проверить графику, ввод, OOBE/рабочий стол и перезапуск с тем же IDE-диском.
