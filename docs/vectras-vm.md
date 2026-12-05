# Профиль C_OS для Vectras VM

[Vectras VM Community](https://github.com/xoureldeen/Vectras-VM-Android) — приложение на базе QEMU. Этот профиль рассчитан на эмулируемый **32-bit x86 PC** и на возможности, которые реально использует ядро C_OS; отдельные версии Vectras/QEMU могут показывать настройки под другими именами или не давать их менять. В Community VM creator доступны machine i440FX (`pc`), CPU `qemu32`, Standard VGA и PS/2 keyboard/mouse.

## Рекомендуемый профиль

| Параметр | Значение | Зачем |
|---|---|---|
| Guest architecture | `i386` / `x86` (32-bit) | Ядро собрано как Multiboot x86 protected-mode, не x86-64. |
| Machine | `pc` / i440FX, legacy BIOS | Нужны обычные PCI, PIC/PIT, 8042 PS/2 и legacy IDE. Не выбирать `q35`/UEFI как первый вариант. |
| Firmware | SeaBIOS / BIOS, не UEFI | ISO загружается через GRUB BIOS и Multiboot1/2. |
| CPU | 1 vCPU, `qemu32` или стандартный i386 CPU с PSE | Упрощает эмуляцию; ядро и GUI однопоточные. Не задавать host-only CPU model. |
| RAM | 256 MiB минимум; 512 MiB предпочтительно для приложений и браузера | Ядро использует ограниченный heap; больший объём даёт запас браузеру и встроенным приложениям. |
| Video | **Standard VGA** (в редакторе Vectras — Standard VGA; QEMU equivalent `-vga std`) с VBE/Bochs DISPI и linear framebuffer | Драйвер знает VGA VBE и BGA-порты `0x01CE/0x01CF`; `virtio-vga`, QXL и 3D GPU не являются целевыми устройствами. |
| Display mode | `1280×720×32`, затем `1024×768×32` / `1024×600×32` | Эти режимы запрашиваются GRUB; драйвер BGA предпочитает 1280×720 вместо принудительного Full HD. |
| Keyboard / pointer | PS/2 keyboard и PS/2 mouse (IntelliMouse wheel, если доступен) | Ввод ОС подключён к legacy 8042 IRQ1/IRQ12. Не использовать USB tablet как единственное устройство указателя. |
| Boot media | ISO как IDE CD/DVD, загрузка с CD первой | GRUB ISO содержит ядро и конфигурацию Multiboot. |
| Data disk | Отдельный raw IDE primary-master, максимум 64 MiB для автоинициализации нового диска | ATA-драйвер использует polling PIO/LBA28; virtio/SATA/AHCI/NVMe не поддерживаются. |
| Network (optional) | NE2000/RTL8029 PCI, user-mode NAT | Только этот legacy Ethernet-профиль подключён к сетевому драйверу; наличие relay/NAT зависит от сборки QEMU и настроек Vectras. |

В редакторе ВМ Vectras выберите guest architecture **i386/x86**, machine **i440FX** (QEMU value `pc`), CPU **qemu32**, 1 core, **Default BIOS**, Graphics **Standard VGA** (QEMU equivalent `-vga std`), Keyboard и Mouse **PS/2**, загрузку с CD/DVD. Выставьте 256 MiB RAM как нижнюю границу; 512 MiB лучше для встроенного браузера и приложений, если хосту хватает памяти. Отключите UEFI, virtio-диск и 3D-ускорение. ISO можно проверить без постоянного диска; для сохранения данных подключите отдельный чистый IDE raw-диск. Не подключайте к C_OSFS диск с нужными данными: разрешённая автоинициализация относится только к полностью нулевому диску до 64 MiB.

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

В Vectras это соответствует загрузочному ISO на CD/DVD, одному IDE-диску и обычному QEMU VGA. Сеть для этого базового теста не нужна. Если на устройстве доступны custom QEMU arguments, эквивалентный optional NIC для сетевого стека C_OS — `-netdev user,id=net0 -device ne2k_pci,netdev=net0`.

## Графический путь и fallback

Нативный `light_renderer` рисует непосредственно в линейный framebuffer с учётом pitch и поддерживает 24- и 32-bpp режимы. Dirty-region перерисовка ограничивает работу изменившимися областями без отдельного промежуточного частичного буфера. UI содержит панель задач, меню «Пуск», окна и светлую/тёмную темы; ввод продолжает поступать от существующих PS/2-драйверов. Текущий активный путь рабочего стола и приложений не использует LVGL или PlutoVG.

Профиль и нативный рендерер уменьшают типичную нагрузку и требования к графической памяти, но сами по себе **не подтверждают**, что приложение Vectras запустит данный ISO на конкретном Android-устройстве. Совместимость по-прежнему требует запуска ISO и проверки картинки, PS/2-ввода, установщика/OOBE и рабочего стола в выбранной версии Vectras.

## Статус проверки

Профиль выведен из требований драйверов C_OS и доступных опций Community VM creator. `make check-vectras-profile` проверяет ELF32/i386, контрольные суммы Multiboot1/2, запрос 1280×720×32 и режимы GRUB; это только статическая проверка. В текущем sandbox отсутствуют `qemu-system-i386`, `grub-mkrescue` и `xorriso`, поэтому ISO и холодный запуск в QEMU/Vectras здесь не проверялись. Успешная компиляция и проверка заголовков — не доказательство совместимости с Vectras. Для подтверждения нужен запуск ISO в выбранной версии Vectras с проверкой картинки, PS/2 ввода, installer/desktop и (отдельно) повторного запуска с одним и тем же IDE-диском.
