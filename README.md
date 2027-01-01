# Pizza Syndicate (Fast Food Tycoon) Modern

A widescreen, high frame rate and compatibility mod that makes the 1999 PC game *Pizza Syndicate*, sold as *Fast Food Tycoon* in the US, playable on modern Windows. It is the follow-up to *Pizza Tycoon* (*Pizza Connection*). Tested on Windows 11.

**[Download](https://github.com/explay/pizza-syndicate-fast-food-tycoon-modern/releases/latest)** · [Install](#install) · [Problems and questions](#problems-and-questions) · [Po polsku](#po-polsku) · [Auf Deutsch](#auf-deutsch)

- Starts without the installer or administrator rights
- True widescreen: the city and restaurant views show more of the map; menus stay 4:3 and centred above a full-width bottom bar
- Cleaner picture in 32-bit colour: no dither patterns in the menus, softer shadows, smooth edges and letters. The artwork itself is unchanged, and it can be switched off
- Sharp, readable text in the full resolution, in the style of the original
- Hints next to the pointer show the whole explanation at once instead of scrolling it through one line
- The "bites out of the desktop" start animation covers the whole screen again
- City zoom from 50% to 200%, and an adjustable mouse pointer size
- Missions of the syndicate in widescreen and with zoom
- Game speed from 0.5x to 8x in the city and 0.5x to 4x in missions, with buttons on the bar
- Up to 240 fps in the city and smoother scrolling, with traffic kept at its own speed

![The same city in the original 4:3 view and with the mod, in widescreen and zoomed out](docs/before-after.jpg)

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

Cars and people move by elapsed time, so a high frame rate does not make them faster. `traffic_hz` only sets how often they are updated. The original did it once per drawn frame; with the default of 32 times per second they drive, walk and wait the same way.

## Controls

| Input | Action |
|---|---|
| F10 | Mod settings, and "Refresh screen" if something is shown wrongly |
| Page Up, Page Down, buttons on the bar | Game speed, also in missions |
| Mouse wheel, numpad + and - | Zoom the city |
| Mouse wheel on a list or long text | Scroll |
| Ctrl + mouse wheel | Mouse pointer size |
| W, A, S, D or arrow keys | Scroll the city |
| Right or middle mouse drag | Scroll the city; hold Ctrl to go faster |

Zoom and pointer size are remembered. Small maps stop zooming out once they fill the view.

## Options

Press F10 in the game, or edit `pizza-modern.ini`: `widescreen`, `max_fps`, `game_speed`, `traffic_hz`, `zoom`, `cursor_size`, `scroll_speed`, `smooth_graphics`, `sharp_text`, `full_hints`, `start_animation`, `log`.

`ddraw.ini`: use `fullscreen=false` for a normal window. Ctrl+Tab releases the mouse pointer.

Leave `singlecpu=true` in `ddraw.ini`. The mod keeps the game itself on one processor core, which it needs, and uses the others for the picture.

## Problems and questions

**Does Pizza Syndicate / Fast Food Tycoon work on Windows 11?** Yes, with this mod and cnc-ddraw.

**Black screen?** Set `renderer=opengl` in `ddraw.ini`, or `renderer=gdi` if that does not help.

**Can I play in 1920x1080, 1440p or on other widescreen monitors?** Yes. The mod takes the shape of your main monitor and shows more of the city instead of stretching the picture. It was tested at 2560x1440.

**The mouse pointer is too big or too small?** Hold Ctrl and turn the mouse wheel.

**Found a problem?** Set `log=1` in `pizza-modern.ini`, repeat it, and [open an issue](https://github.com/explay/pizza-syndicate-fast-food-tycoon-modern/issues/new/choose) with `pizza-modern.log`.

**Where can I get the game?** This project cannot help with that; you need your own copy.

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

Dzięki temu modowi zagrasz w *Pizza Syndicate* z 1999 roku na Windows 11. Mod dodaje obraz panoramiczny, zoom w mieście i wygładzoną grafikę, a gra działa płynnie, nawet w 240 FPS. Obsługuje polską wersję 1.02.

1. Pobierz [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw/releases) i skopiuj plik `ddraw.dll` do folderu z grą.
2. Do tego samego folderu wrzuć `dsound.dll`, `ddraw.ini` i `pizza-modern.ini` z paczki z modem.
3. Uruchom `Pizza.exe`. Ustawienia moda są pod klawiszem F10.

Samej gry tu nie ma, musisz mieć własną kopię. Jeśli masz też niemiecki dodatek Mission CD, możesz go [spolszczyć](polish-mission/README.md).

## Auf Deutsch

Mit dieser Mod läuft *Pizza Syndicate* von 1999 unter Windows 11: im Breitbild, mit Zoom in der Stadt, geglätteter Grafik und bis zu 240 FPS. Unterstützt wird die deutsche Version mit der Mission CD.

1. [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw/releases) herunterladen und die `ddraw.dll` in den Spielordner kopieren.
2. `dsound.dll`, `ddraw.ini` und `pizza-modern.ini` aus dem Download der Mod dazukopieren.
3. `Pizza_Mission.exe` starten. Dafür muss die Mission CD eingelegt oder als Image gemountet sein.

Mit F10 öffnest du die Einstellungen. Das Spiel selbst ist nicht enthalten.
