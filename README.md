# ESP32 Mini TV · мини-телевизор на ESP32-S3

**[Русский](#русский) · [English](#english)**

A tiny retro TV that plays a live TV channel over Wi-Fi: **ESP32-S3-Zero + 1.69" ST7789 IPS + MAX98357A**, picture and sound in sync.
Built for the Mari El channel **МЭТР ТВ**, works with any RTMP stream through a small relay.

| | | |
|---|---|---|
| ![Live picture](docs/photos/cat.jpg) | ![Morning show splash](docs/photos/utro.jpg) | ![METR logo](docs/photos/logo.jpg) |

🎬 **[Demo video / видео (21 s)](docs/demo.mp4)**

![System overview](docs/schematics/system-overview.png)

---

## Русский

Маленький ретро-телевизор показывает прямой эфир телеканала по Wi-Fi. Внутри ESP32-S3-Zero, IPS-экран 1,69" 240×280 и I2S-усилитель с динамиком. Видео и звук идут синхронно.
Корпус напечатан на 3D-принтере: это проект [Megazoids-Hut/Mini-ESP32-TV](https://github.com/Megazoids-Hut/Mini-ESP32-TV).

### Как это работает

1. **Ретранслятор** (`relay/`, Go + ffmpeg) берёт RTMP-поток канала и отдаёт два HTTP-потока: MJPEG 280×158 ~12 к/с и MP3 48 кбит/с моно. ffmpeg работает, только пока кто-то смотрит.
2. **ESP32-S3** принимает оба потока по Wi-Fi и складывает кадры в jitter-буфер в PSRAM (по умолчанию ~7 с). Ядро 0 декодирует JPEG, ядро 1 масштабирует кадр до 280×240 и выводит его на экран по SPI 40 МГц.
3. **Звук**: MP3 декодируется (libhelix из ESP8266Audio) и уходит по I2S на MAX98357A. Звук подстраивается под видео ресемплингом ±3 %.

### Возможности

- **A/V-синхронизация.** Каждый JPEG-кадр и каждый MP3-фрагмент получает метку времени прихода. И видео, и звук играются с одинаковой задержкой. Мелкий рассинхрон убирает ресемплинг, крупный — пропуск или вставка.
- **Автосброс.** Если задержка видео или звука больше 12 с, рассинхрон больше 2 с дольше 5 с или звука нет дольше 10 с при идущем видео, буфер сбрасывается. Между сбросами пауза не меньше 20 с, в Serial пишется `AV reset: <причина>`.
- **Ретро-эффект.** Снег и бегущая полоса при обрыве, строки развёртки, мягкий шум вместо щелчков. Короткое нажатие BOOT включает или выключает эффект.
- **Веб-интерфейс** на `http://minitv.local`: состояние (fps, буфер, задержки, RSSI), громкость, буфер, логотип, эффекты, источник потока, до 5 сетей Wi-Fi, перезагрузка. Есть JSON API: `/api/status`, `/api/config`, `/api/reboot`.
- **Первая настройка.** Если сохранённых сетей нет или BOOT удержан 2 с при включении, поднимается точка `MiniTV-Setup` с captive-порталом.

### Комплектующие (BOM)

| Деталь | Примечание |
|---|---|
| Waveshare **ESP32-S3-Zero** | ESP32-S3FH4R2: 4 МБ flash, 2 МБ PSRAM, USB-C |
| Дисплей **1,69" IPS ST7789V**, 240×280, SPI | 8 выводов: GND VCC SCL SDA RES DC CS BLK |
| Усилитель **MAX98357A** (I2S, класс D, 3 Вт) | |
| Динамик **YDSB-2828** | 28×28×13 мм, 4 Ом, 2 Вт |
| Корпус | [Megazoids-Hut](https://github.com/Megazoids-Hut/Mini-ESP32-TV), STL в `case/` |
| Блок питания USB 5 В ≥ 1 А, провода, припой | |

### Схема подключения

![Полная схема](docs/schematics/wiring-full.png)

| Дисплей ST7789 | ESP32-S3-Zero | | MAX98357A | ESP32-S3-Zero |
|---|---|---|---|---|
| VCC | 3V3 | | VIN | 5V |
| GND | GND | | GND | GND |
| SDA (MOSI) | GPIO11 | | BCLK | GPIO4 |
| SCL (SCLK) | GPIO12 | | LRC | GPIO5 |
| CS | GPIO10 | | DIN | GPIO6 |
| DC | GPIO9 | | SD | не подключён |
| RES (RST) | GPIO8 | | GAIN | не подключён (9 дБ) |
| BLK (BL) | GPIO7 | | + / − | динамик |

> ⚠️ Динамик подключается **только к выходам + и − усилителя**, не к GND. Дисплей питается от **3V3**, усилитель от **5V**.

Отдельные схемы: [дисплей](docs/schematics/wiring-display.png) · [усилитель](docs/schematics/wiring-amp.png). SVG-исходники и генератор лежат в `docs/schematics/`.

### Сборка и прошивка

Нужны [arduino-cli](https://arduino.github.io/arduino-cli/), **ESP32 core 3.3.12** и библиотеки TFT_eSPI, TJpg_Decoder и ESP8266Audio.

```bash
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index && arduino-cli core install esp32:esp32@3.3.12
arduino-cli lib install TFT_eSPI TJpg_Decoder ESP8266Audio

cp firmware/esp32_minitv/secrets.example.h firmware/esp32_minitv/secrets.h   # впишите Wi-Fi и адрес потока
scripts/build.sh                                  # сборка в build-out/
PORT=/dev/ttyACM0 scripts/build.sh upload         # прошивка (Windows: PORT=COM7)
```

Параметры платы: `ESP32S3 Dev Module`, **Partition: Huge APP (3MB No OTA)**, **PSRAM: QSPI**, **USB CDC On Boot: Enabled**, Flash 4 MB.
Пины TFT_eSPI передаются флагами в `scripts/build.sh`, редактировать `User_Setup.h` библиотеки не нужно. В Arduino IDE те же `#define` можно вписать в `User_Setup.h`; они есть в шапке `esp32_minitv.ino`.

Готовый `.bin` можно залить и через esptool: `esptool.py --chip esp32s3 -p PORT write_flash 0x10000 esp32_minitv.ino.bin`.

### Ретранслятор

См. [`relay/README.md`](relay/README.md). Клиентам из локальной сети ключ не нужен. Извне нужен `?key=...`; ключ лежит в отдельном файле, не в git.

---

## English

A tiny retro TV that plays a live channel over Wi-Fi: ESP32-S3-Zero, a 1.69" 240×280 IPS screen and an I2S amp with a speaker, with picture and sound in sync.
The 3D-printed case is [Megazoids-Hut/Mini-ESP32-TV](https://github.com/Megazoids-Hut/Mini-ESP32-TV).

### How it works

1. **Relay** (`relay/`, Go + ffmpeg) turns the channel's RTMP stream into MJPEG 280×158 at ~12 fps plus MP3 at 48 kbps mono, over plain HTTP. ffmpeg runs only while someone is watching.
2. **ESP32-S3** fetches both streams, keeps a ~7 s jitter buffer of compressed frames in PSRAM, decodes JPEG on core 0, then scales to 280×240 and pushes over 40 MHz SPI on core 1.
3. **Audio**: MP3 goes through libhelix (from ESP8266Audio) and out over I2S to the MAX98357A, resampled ±3 % to follow the video clock.

### Features

- **A/V sync.** Every JPEG frame and MP3 chunk is stamped on arrival and both play at the same delay. Small drift is fixed by resampling, big drift by skipping or padding.
- **Auto-reset.** The buffers reset when video or audio latency goes over 12 s, sync error stays over 2 s for 5 s, or audio is missing for 10 s while video plays. Resets are at least 20 s apart and logged as `AV reset: <reason>`.
- **Retro look.** Snow and a rolling band on dropouts, scanlines, and soft hiss instead of clicks. A short BOOT press toggles the effect.
- **Web UI** at `http://minitv.local`: status (fps, buffer, latencies, RSSI), volume, buffer size, logo, effects, stream source, up to 5 Wi-Fi networks and reboot. JSON API: `/api/status`, `/api/config`, `/api/reboot`.
- **First setup.** With no saved network, or BOOT held for 2 s at power-on, the board starts the `MiniTV-Setup` AP with a captive portal.

### Bill of materials

ESP32-S3-Zero (4 MB flash / 2 MB PSRAM) · 1.69" ST7789V 240×280 SPI IPS · MAX98357A · YDSB-2828 speaker (4 Ω 2 W, 28×28 mm) · Megazoids-Hut case (STL in `case/`) · 5 V ≥ 1 A USB supply.

### Wiring

See the [full diagram](docs/schematics/wiring-full.png) and the table above:
- **Display:** VCC→3V3, GND→GND, SDA→GPIO11, SCL→GPIO12, CS→GPIO10, DC→GPIO9, RES→GPIO8, BLK→GPIO7.
- **Amp:** VIN→5V, GND→GND, BCLK→GPIO4, LRC→GPIO5, DIN→GPIO6, SD and GAIN not connected (9 dB). The speaker goes **only** to the amp's +/− outputs, never to GND.

### Build & flash

Use arduino-cli with **ESP32 core 3.3.12** and the libraries TFT_eSPI, TJpg_Decoder and ESP8266Audio. Board settings: Huge APP partition, QSPI PSRAM, USB CDC On Boot enabled. Copy `secrets.example.h` to `secrets.h`, then run `scripts/build.sh` (add `upload` with `PORT=...` to flash). See the commands in the Russian section above.

### Credits & license

- Code: **MIT** © 2026 Mikhail Pirogov, [Pirogov Lab](https://pirogovlab.ru).
- Case STL: [Megazoids-Hut/Mini-ESP32-TV](https://github.com/Megazoids-Hut/Mini-ESP32-TV) (The Unlicense), a remix of Moononournation's *Mini Retro TV*.
- The METR logo and splash images belong to ГАУК «Марий Эл Телерадио» and are not covered by the MIT license.
- Libraries: TFT_eSPI and TJpg_Decoder by Bodmer, ESP8266Audio by Earle F. Philhower (libhelix MP3).
