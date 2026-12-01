# minitv-relay

Tiny Go server that turns a live RTMP stream into two HTTP streams the ESP32 can digest:

- `/metr.mjpg` — MJPEG (`multipart/x-mixed-replace`), 280 px wide, ~12 fps, JPEG q=7 (~4–6 KB/frame)
- `/metr.mp3` — MP3 48 kbps mono, 44.1 kHz
- `/metr.jpg` — single snapshot
- `/temp` — JSON `{"t":-1.0}` air temperature from the METR widget (`https://metr12.ru/pogoda/widget.html`), cached ~8 min; does not touch the media streams

ffmpeg runs only while somebody is watching (lazy start, stops 10 s after the last client).
Clients from private / loopback IPs are allowed without a key; everybody else needs `?key=<value from key file>`.
Limits: `-max` total clients (default 10), `-perip` per IP (default 2).

```bash
go build -o minitv-relay .
echo "some-long-random-key" > key.txt     # optional, keep it out of git
./minitv-relay -src rtmp://127.0.0.1/live/yourstream -listen :8090 -ffmpeg /usr/bin/ffmpeg -keyfile key.txt -perip 4
```

Flags: `-src`, `-listen`, `-ffmpeg`, `-vf` (default `fps=12,scale=280:-2:flags=bilinear`), `-q`, `-abr`, `-keyfile`, `-log`, `-max`, `-perip`, `-weather`, `-temp-cache`.
