# Pizza Syndicate (Fast Food Tycoon) Modern

A widescreen, high frame rate and compatibility mod that makes the 1999 PC game *Pizza Syndicate*, sold as *Fast Food Tycoon* in the US, playable on modern Windows. It is the follow-up to *Pizza Tycoon* (*Pizza Connection*). Tested on Windows 11.

**[Download](https://github.com/explay/pizza-syndicate-fast-food-tycoon-modern/releases/latest)** · [Install](#install) · [Problems and questions](#problems-and-questions) · [Po polsku](#po-polsku) · [Auf Deutsch](#auf-deutsch)

- Starts without the installer or administrator rights
- True widescreen: the city and restaurant views show more of the map; menus stay 4:3 and centred
- Cleaner picture in 32-bit colour: no dither patterns in the menus, softer shadows, smooth edges and letters. The artwork itself is unchanged, and it can be switched off
- The "bites out of the desktop" start animation covers the whole screen again
- City zoom from 50% to 200%, and an adjustable mouse pointer size
- Up to 240 fps in the city and smoother scrolling, with traffic kept at its own speed

![City view in widescreen](docs/screenshot.jpg)

You need your own copy of the game. No game files are included, and `Pizza.exe` is never modified.

## Supported versions

| Version | Size of `Pizza.exe` |
|---|---|
| Pizza Syndicate 1.02, Polish | 1,426,432 bytes |
| Fast Food Tycoon / Pizza Syndicate, English | 1,424,384 bytes |
| Pizza Syndicate + Mission CD, German (`Pizza_Mission.exe`) | 1,447,424 bytes |

The German version checks for its CD: keep the disc in the drive, or its image mounted.

Other versions still start, but without widescreen or the higher frame rate.

## Install

1. Download [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw/releases) and copy its `ddraw.dll` into the game folder.
2. Copy `dsound.dll`, `ddraw.ini` and `pizza-modern.ini` from this mod into the same folder.
3. Run `Pizza.exe`.

To uninstall, delete those four files.

## Mission CD in Polish (spolszczenie)

An optional extra: [polish-mission](polish-mission/README.md) builds an unofficial Polish version of the German Mission CD from your own Polish and German copies of the game. It is a separate download in the releases and contains no game files.

## Traffic speed

The original moved cars and people once per drawn frame, so their speed depended on the PC. The default of 32 steps per second is an estimate based on the 20 ms pause the game makes between frames.

## Controls

| Input | Action |
|---|---|
| F10 | Mod settings |
| Mouse wheel, numpad + and - | Zoom the city |
| Ctrl + mouse wheel | Mouse pointer size |
| Arrow keys, right mouse drag | Scroll the city |

Zoom and pointer size are remembered. Small maps stop zooming out once they fill the view.

## Options

Press F10 in the game, or edit `pizza-modern.ini`: `widescreen`, `max_fps`, `traffic_hz`, `zoom`, `cursor_size`, `scroll_speed`, `smooth_graphics`, `start_animation`, `log`.

`ddraw.ini`: use `fullscreen=false` for a normal window. Ctrl+Tab releases the mouse pointer.

Leave `singlecpu=true` in `ddraw.ini`. The mod keeps the game itself on one processor core, which it needs, and uses the others for the picture.

## Problems and questions

**Does Pizza Syndicate / Fast Food Tycoon work on Windows 11?** Yes, with this mod and cnc-ddraw. Windows 10 should work too but has not been tested.

**Black screen?** Set `renderer=opengl` in `ddraw.ini`, or `renderer=gdi` if that does not help.

**Can I play in 1920x1080, 1440p or on other widescreen monitors?** Yes. The mod takes the shape of your main monitor and shows more of the city instead of stretching the picture. It was tested at 2560x1440.

**The mouse pointer is too big or too small?** Hold Ctrl and turn the mouse wheel.

**Where can I get the game?** This project cannot help with that; you need your own copy.

## Not fully tested yet

Clicking buildings while zoomed in, moving furniture inside restaurants, saving, and very long sessions. Use a new save slot the first time, and please report problems with `log=1` set and `pizza-modern.log` attached.

## Build

Run `build.cmd` with a 32-bit MinGW `gcc` on `PATH`, for example [w64devkit](https://github.com/skeeto/w64devkit) x86.
`release.cmd` also packs the zip for a release.

Technical details are in [docs/NOTES.md](docs/NOTES.md).

## Contributing

Bug reports, tests of other versions of the game and code are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md).

## Credits

- [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) by FunkyFr3sh does the output to the screen. It is a separate download under its own MIT license.
- The edge smoothing uses a rule from Hyllian's xBR filter; the code here was written for this mod.

## License

[MIT](LICENSE), for this mod's own code. `dsound.dll` also contains parts of the MinGW-w64 runtime; see [its notices](licenses/COPYING.MinGW-w64-runtime.txt).

This is an unofficial fan project, not affiliated with or endorsed by the makers or publishers of the game. The game, its names and the artwork in the screenshot belong to their respective owners, and the MIT license does not cover them.

## Po polsku

Jak uruchomić *Pizza Syndicate* na Windows 11? Ten mod do gry z 1999 roku dodaje obsługę współczesnego Windowsa: prawdziwy obraz panoramiczny, przybliżanie miasta, do 240 kl./s i czystsza grafika. Działa z polską wersją 1.02. Potrzebujesz własnej kopii gry. Pobierz [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw/releases), skopiuj `ddraw.dll` oraz `dsound.dll`, `ddraw.ini` i `pizza-modern.ini` z tego moda do folderu gry i uruchom `Pizza.exe`. Ustawienia są pod F10. Spolszczenie dodatku Mission CD: [polish-mission](polish-mission/README.md).

## Auf Deutsch

Mod für *Pizza Syndicate* (1999) unter Windows 11: echtes Breitbild, Zoom in der Stadt, bis zu 240 Bilder pro Sekunde und saubereres Bild. Unterstützt wird die deutsche Version mit Mission CD (`Pizza_Mission.exe`); die CD oder ihr Abbild muss eingelegt sein. Kopiere `ddraw.dll` aus [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw/releases) sowie `dsound.dll`, `ddraw.ini` und `pizza-modern.ini` aus diesem Mod in den Spielordner und starte das Spiel. F10 öffnet die Einstellungen.
