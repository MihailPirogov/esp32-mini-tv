# Case / Корпус

The STL files in `megazoids-hut/` are from **[Megazoids-Hut/Mini-ESP32-TV](https://github.com/Megazoids-Hut/Mini-ESP32-TV)**
(a remix of Moononournation's *Mini Retro TV*). Author's license note: *"My PCB Gerber files and STLs are released under
The Unlicense"*. Copied unchanged — all credit to Megazoid. Thingiverse: https://www.thingiverse.com/thing:6330378

Файлы STL в папке `megazoids-hut/` — из проекта **Megazoids-Hut/Mini-ESP32-TV**, лицензия автора — The Unlicense.
Скопированы без изменений, вся благодарность автору.

| File | Part |
|---|---|
| `body.stl` | main body / корпус |
| `front_v2.stl` | front bezel, updated (`front.stl` — first version) / передняя рамка |
| `back.stl`, `back_holder.stl` | back cover and holder / задняя крышка и держатель |
| `grill.stl` | speaker grill / решётка динамика |
| `button.stl` | button cap / кнопка |
| `spacers.stl` | spacers / проставки |

Notes for this build: the original case is designed for a D1 mini ESP32 on a custom PCB and a 34.8×11.2 mm speaker.
Here the ESP32-S3-Zero, MAX98357A and the 28×28 mm YDSB-2828 speaker are wired point-to-point without the PCB,
so mounting may need a little hot glue or adjustment. Printed in dark blue + grey PLA.

## Parametric case v6 / параметрический корпус v6
`v6/` — own parametric OpenSCAD retro-TV case with fitted niches for the ESP32-S3-Zero, 1.69" ST7789 module, MAX98357A and YDSB-2828 speaker (STL, previews, README in Russian).
`v6/` — собственный параметрический корпус (OpenSCAD) с нишами под ESP32-S3-Zero, дисплей 1,69", MAX98357A и динамик YDSB-2828: STL, превью, README.

## Retro front v7 / ретро-перед v7
`v7/` — the original Megazoid body unchanged + a new retro front (CRT bezel, fake knobs, speaker grille), same mating geometry, prints without supports; fit report included.
`v7/` — оригинальный корпус Megazoid без изменений + новый ретро-перед (рамка ЭЛТ, ручки, решётка динамика), та же посадка, печать без поддержек; отчёт о посадке приложен.

## Retro front v8 on our board-socket front / ретро-перед v8 на нашем переде с подложкой
`v8/` — our front with the socket/backing for the 1.69" display board (`minitv_front_socket_knobs`), socket and slab unchanged, only the face redone in the v7 retro style; fit report included.
`v8/` — наш перед с гнездом/подложкой под плату дисплея 1,69", подложка и плита без изменений, переделано только лицо в ретро-стиле v7; отчёт о посадке приложен.
