# Development notes

Main target: `Pizza.exe` 1.02 (Polish build, 1,426,432 bytes, linked 2000-01-25, base 0x400000, no relocations). The English build is supported too, see Builds.
Nothing on disk is patched. `dsound.dll` is a proxy that patches the running game; cnc-ddraw (`ddraw.dll`) does the output.

## Status
- [x] Polish 1.02 and English builds: start, menus, widescreen city, 160-200 fps, borderless fullscreen with OpenGL, real mouse
- [x] Bottom bar: icons spread over the full width; a copy of the unlit bar is widened and lit icons are drawn on top (`bottom_bar`, `lit_icons`)
- [x] 4:3 screens: sides filled with the blurred, darkened colours of the whole screen (`wash_update`, `wash_row`), drawn in 32-bit colour
- [x] Cursor, dragged item and tooltip are separate overlays; drawing mode 4 is disabled because it bypasses them
- [x] Pointer confined to the game when it comes to the front (`confine_pointer`)
- [x] Output at twice the interface resolution (`OS`); the city is scaled separately (`enlarge`)
- [x] Zoom 50-200% (`show_zoom`), limited by map size; pointer size (`compose_sprite`)
- [x] Detail (`h_level`, `to_nominal`): the magnifiers are scales 1, 2, 4 (8 = overview) with their own graphics; the most detailed one that gives the same picture is used. The game must always find its own scale and view size (three copies) when it sets something, or cities open at the wrong place
- [x] News and help over the wide bar (`lift_book`): what differs from the bar saved before they opened (`g_snap`) is laid on top, centred
- [x] Mouse wheel on sliders (`wheel_slider`): objects of type 14; +0xf8/+0xfc/+0x100 minimum, maximum, value; +0x114/+0x118 track; +0x13c vertical. Moved by sending a press, a move and a release
- [x] Polish build: all main menus, magnifiers, city switching and restaurant tabs open correctly at 100% zoom
- [x] English build: zoom, magnifiers, full screen view
- [x] German Mission CD build (`Pizza_Mission.exe`, 1,447,424 bytes): intro, menus, city, zoom and full screen view work; needs its disc or a mounted image.
- [x] 32-bit output and clean-up filter (`smooth.c`): dedither, soft shadow dots (city only), doubled with blended edges; only changed rows are redone, on up to 8 threads. The game still draws in 16-bit
- [x] Sharp text (`text.c`): the function that draws one letter is found by its bytes, no address table. Letters are remembered with the pixels below them, taken off a copy of the interface and drawn again at twice the size. Fonts made from Comic Sans MS (all Polish ones, two of the seven English/German ones) use the Windows font, the others are enlarged
- [x] Full hints (hint.c): the box is made by one function (0x455470: title, two lines, long text), found by its bytes; +0x180 text width, +0x184 last row, +0x5a4 time of the next redraw, +0x5ac wait before scrolling (-1 = never). The game only makes the empty box; the mod wraps and draws the text (`h_done`), `hint_paper` colours it
- [x] Start animation (`intro.c`) replaces the function that contains `push SRCAND`; it is found by its bytes, no address table. It has its own thread because the Mission CD build only handles messages of its main window
- [x] Processor cores (`game_free_cores`, `h_thread`): cnc-ddraw with `singlecpu=true` pins the whole process to core 0. Only the game's own threads stay there now; the workers and the renderer use the rest
- [x] Frame limiter (`h_sleep`): the main loop sleeps only for the rest of the frame
- [x] Original 4:3 view (`widescreen=0`)
- [x] Full screen view with the building panel (`g_full == SIDE`): the game asks for the view 0,0,625,600
- [x] Repainting (`hook_repaint`): the game leaves out its background where the city covers it; it now compares with the original place of the view (`g_view`), and the hole is cleaned before popups are drawn. Found by its bytes, no address table
- [x] Bottom bar on menu screens (`has_bar`, `menu_bar`): recognised by the panel between the icons
- [x] Lists over the bar (`lift_popup`): whatever differs from the bar of the frame before and is joined to a change above it is taken off and laid on top in one piece (`g_book`). The help unrolls and starts like a list, hence `g_hanging`. In the city, a popup whose pixels go on over the edge of a panel moves with that panel (`anchor_from`)
- [x] Change of screen (`bar_gaps`): the last picture of a mission must not be taken for the bar that a list hangs over, nor for the plain bar (`g_idle`). `forget` ("Refresh screen") drops all pictures remembered
- Tests on another desktop still move the real pointer (`SetCursorPos`, `ClipCursor`): block these in the test build
- Testing without a window: start the game on another desktop (`CreateDesktop`, `lpDesktop`), `test_input=1` takes posted mouse messages + `WM_APP`, `dump=1` writes the picture to `dump-out.bmp`
- [x] Videos are 12 fps in the files (also those of the Mission CD). `log=1` shows the frames per second and the longest wait; 12 fps measured full screen and in message boxes
- Smooth videos (made-up frames between the 12 per second) were tried and dropped: they looked bad
- [x] Icons under the pointer (`find_lit`, `g_base`, `one_icon`): the bar is remembered without the icon under the pointer, the difference is that icon. Test the bar by hovering over each icon on several screens, not only by clicking; `SetCursorPos` alone does not make them grow, relative mouse input does
- [x] Mission CD compared with the Polish version: same video files, player code, frame times and speed in the city
- [x] Dragging the city (`drag_message`): done by the mod, because the game resets the pointer after every mouse message and counts queued ones twice
- [x] `SetCursorPos`: cnc-ddraw overwrites the import, so `hook_setcursor` checks it twice a second and puts ours back in front
- [x] Game speed (`find_naps`): one thread moves the clock on every 3125 ms, another runs the restaurants ten times a second; their Sleep calls are scaled. Buttons: `speed_draw`, `speed_message`
- [x] Walking (`hook_walk`): paths advance by timeGetTime (0x403e5a) and so do waits at crossings; those four calls get a clock that runs at the game speed
- [x] Mission speed (`g_mission_speed`, 0.5x to 4x, not saved, 1x at every start): timeGetTime and Sleep called from the mission code (`mission_code`), explosions (`g_blast`) and the countdown (`g_countdown`, game+0x2988 in ms, 10 ms per Sleep(10)). Above 300 ms per step the game skips time, hence 4x at most. Countdown per real second: 0.46, 0.91 (1x), 1.86 (2x), 3.76 (4x)
- [x] Cars and people compared with one update per frame (`max_fps=0`), same save, 2 x 40 s: moving 54/53% against 54/52% with the mod at 1x, median speed 17/17 against 17/16, 90th percentile 60/59 against 60/54. At 8x: moving 52/51%, 90th percentile 484/480
- [x] Small mission maps (`pad_view`): the game crashes (0x4042fd) if its view is much larger than the map, so the view is reduced to the map and centred on black
- [x] Missions (`g_full == MISSION`, `hook_mission`): the game takes their view from one static rectangle (15,15,626,522); a size used nowhere else marks them. Two pieces of code contain the old position as numbers
- [x] Carried items hang by their top left corner and can be about 400 pixels wide (`ITEM`). Above a pizza the game hides the pointer (+0x18a74) but not the item
- [x] Pause of the restaurants (`h_pause`): 0x43f040 sets +0x60 and waits for +0x64, 0x43f090 clears +0x60. The thread (0x43f0a0) clears +0x64 up to 20 ms later, so a pause right after a resume was lost (recorded: 31 ms apart, in "dzialania szefa") and customers were updated during the mission
- [x] City name above the clock (`find_label`): drawn on its own surface, then copied to the bar
- [x] Mouse wheel: a slider is switched off (flag 1 at +0x24) until the game has finished a move; notches are kept until then (`slider_busy`)
- [x] Sounds (`hook_sounds`): play, stop and volume do not check whether a sound is loaded (52 bytes each: 8 buffers, size, 0 = unloaded). Crash address 0x48615a in `except.txt`, or damaged memory later on
- [x] Settings panel on F10 (`panel.c`), drawn with GDI over the final picture

## cnc-ddraw settings that matter
`maxgameticks=-1` (default 0 caps the game at 60 fps), `windowed=true`, `fullscreen=true` for borderless, `maintas=true`.

## Builds
The tables of addresses live in `src/game.c` (`k_builds`). The English build (1,424,384 bytes) is the same code at shifted addresses; menu manager fields after about +0x1d1f0 are 8 bytes further. New builds were mapped by matching unique 12-instruction sequences between disassemblies.

With cnc-ddraw, `renderer=auto` selects Direct3D 9, which displayed nothing in borderless fullscreen on the test PC (also with widescreen off). OpenGL and GDI work.

## Resource files
`.res`: int32 size of the index, int32 number of files, `Software2000`, then per file: name, 0, int32 size, int32 offset; then the data. `mission.res` overrides `language.res`.
`language.ldf`: int32 count, then texts ending with 0. German and English have the same order; the Polish release moved six texts (see `Get-PolishIndex` in `polish-mission/make-polish.ps1`).
`.rec` (menus): texts are addressed by offset; the length of the help text block comes right before it.

`.fnt`: 224 letters from code 32: width in bytes (2 per pixel), height, x offset, y offset (224 bytes each), int16 data size (448 bytes), advance (224 bytes), int16 line height, int16 ascent, then the data: 0 + n = n clear pixels, otherwise coverage 1-15.

## Addresses (Polish build)
| Address | Meaning |
|---|---|
| 0x54ddc8 / 0x54ddcc | screen width / height variables (`DEBUG` switch sets 1024x768) |
| 0x55f1e0 | "app active" flag; cleared if WM_DISPLAYCHANGE does not match the size above |
| 0x561ca4 | menu manager; +0x1d1fc view active, +0x1d214 view rect, +0x1d260 menu id |
| 0x55a47c | game world; +0x3af4 view rect |
| 0x4751d0, 0x475030 | set view rect (thiscall l,t,r,b) |
| 0x474d80 | render city, called from 0x4a40f7 |
| 0x431ee0 | move cars/people, once per rendered frame |
| map +0x6c/+0x70, +0xcf7c | scroll position, view rect; *(map+0xcf78)+0x5b96 = 0 forces a full redraw |
| 0x561c90 | "scrolled" flag, updates the small map |
| 0x435be0 / 0x435d40 | set scroll / scroll by delta (right mouse drag, 0x561c80/88) |
| 0x4a34e0 | present: cursor, tooltip, flip (0x482c60) |
| 0x452757 | main loop Sleep(20); Sleep(1) while dragging |
| 0x49e800 | cursor thread, 20 ms wait |
| 0x4a4860 | window procedure |

Command line: `AUTOLOAD` (load last save), `DEBUG`, `NOSOUND`, `NOVIDEO`, `JUSTGO`.

## Testing
With `log=1` the log shows once a second how long each stage of a frame takes, in microseconds. "game" is everything outside the mod, including the wait of the frame limiter.

`test_input=1` accepts mouse messages posted as WM_APP + message; `dump=1` writes the raw game surface and the final picture.

cnc-ddraw fakes window size, clip area and cursor position for code inside the game process, even through GetProcAddress. Check those from another process.
