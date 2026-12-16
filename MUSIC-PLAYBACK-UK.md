# Як запускати музику через PLAY.VGE

`PLAY.VGE` — окрема 16-бітна програма V-Gate OS. Вона не відкриває MP3 або
WAV напряму: програма шукає у корені FAT16-образу файл із точним ім’ям
`SONG.PCM` і передає його через Intel HDA.

## Формат музичного файла

`SONG.PCM` має бути raw PCM без заголовка:

- 44 100 Гц;
- stereo;
- signed 16-bit little-endian.

Конвертація MP3 у macOS/Linux:

```bash
ffmpeg -i "music.mp3" -ar 44100 -ac 2 -f s16le source/build/SONG.PCM
```

Покладіть `SONG.PCM` у `source/build/` перед запуском `python3 build.py` —
скрипт автоматично запише його в корінь FAT16-образу.

## Запуск у V-Gate OS

1. Завантажте `vgate-bios-hdd.img` у QEMU або VirtualBox.
2. Якщо автоматично відкрився Aurora GUI, вийдіть із нього до текстової
   консолі.
3. Виконайте:

```text
run PLAY.VGE
```

4. Під час відтворення натисніть будь-яку клавішу, щоб зупинити музику.

Програма виводить повідомлення `Cannot load \\SONG.PCM`, якщо файл відсутній,
має інше ім’я або для нього недостатньо пам’яті. Повідомлення про HDA означає,
що аудіоконтролер не пройшов ініціалізацію.

## Важливо

`PLAY.VGE` працює після виходу з GUI, оскільки використовує власний режим
аудіоініціалізації. У QEMU для аудіо додайте Intel HDA:

```bash
qemu-system-i386 -drive format=raw,file=source/build/vgate-bios-hdd.img \
  -m 16M -audiodev driver=coreaudio,id=hda \
  -device ich9-intel-hda -device hda-duplex,audiodev=hda
```
