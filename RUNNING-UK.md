# Запуск V-Gate OS Aurora

Ця версія завантажується в режимі BIOS/i386 із дискового образу FAT16.

## Збірка

Потрібні Python 3, NASM і FFmpeg (скрипт перетворює `assets/startup.mp3` у
PCM-файли). У macOS/Linux:

```bash
cd source
python3 build.py --nasm nasm
```

На macOS FFmpeg можна встановити через Homebrew: `brew install ffmpeg`.

Результат: `source/build/vgate-bios-hdd.img`.

Якщо NASM не доданий у `PATH`, передайте повний шлях до виконуваного файла:

```bash
python3 build.py --nasm /шлях/до/nasm
```

## QEMU

Запуск зі збереженням змін у дисковому образі:

```bash
qemu-system-i386 \
  -drive format=raw,file=source/build/vgate-bios-hdd.img \
  -m 16M
```

Для тесту без запису змін додайте `-snapshot`:

```bash
qemu-system-i386 -snapshot \
  -drive format=raw,file=source/build/vgate-bios-hdd.img \
  -m 16M
```

Для перевірки звуку в QEMU використайте:

```bash
qemu-system-i386 \
  -drive format=raw,file=source/build/vgate-bios-hdd.img \
  -m 16M -audiodev driver=coreaudio,id=hda \
  -device ich9-intel-hda -device hda-duplex,audiodev=hda
```

## VirtualBox

Найнадійніший варіант — конвертувати образ у VDI:

```bash
VBoxManage convertfromraw source/build/vgate-bios-hdd.img \
  source/build/vgate-bios-hdd.vdi --format VDI
```

Створіть VM типу **Other/Unknown (32-bit)**, BIOS/Legacy BIOS, 16–32 MB RAM,
без EFI, і під’єднайте `source/build/vgate-bios-hdd.vdi` як основний IDE-диск.
Запустіть VM. Якщо VirtualBox показує EFI-екран, вимкніть EFI в налаштуваннях
VM і запустіть її знову.

Створити VM з командного рядка можна так:

```bash
VBoxManage createvm --name "V-Gate OS Aurora" --register
VBoxManage modifyvm "V-Gate OS Aurora" --memory 32 --ostype Other --firmware bios
VBoxManage storagectl "V-Gate OS Aurora" --name IDE --add ide
VBoxManage storageattach "V-Gate OS Aurora" --storagectl IDE --port 0 --device 0 \
  --type hdd --medium source/build/vgate-bios-hdd.vdi
VBoxManage startvm "V-Gate OS Aurora" --type gui
```

## Перевірка після запуску

У консолі V-Gate можна виконати:

```text
dir
mem
run GE.VGE
```

Для звуку після старту перевірте `SYSTEM/HDA.LOG` командами `cd SYSTEM`,
потім `type HDA.LOG`. QEMU-тест не гарантує сумісність із фізичним ПК.

## Підготовка коміту GitHub

У корені цього каталогу:

```bash
git init
git add .
git commit -m "Update V-Gate OS Aurora"
git branch -M main
git remote add origin https://github.com/<USER>/<REPOSITORY>.git
git push -u origin main
```

Не додавайте `source/build/`, `source/out/`, ZIP-файли, `.DS_Store` або
`__pycache__`: вони вже виключені правилами `.gitignore`.
