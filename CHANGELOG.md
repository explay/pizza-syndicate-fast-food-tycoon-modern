# Changelog

## 1.4.3

- Fixed: the bottom bar was mixed up after a mission of the syndicate was left (since 1.4.2)
- Fixed: an icon of the bottom bar could be shown twice after a menu was closed (since 1.4.2)
- New: "Refresh screen" in the mod settings (F10) draws everything anew, in case something is ever shown wrongly

## 1.4.2

- Fixed: lists opened with the right mouse button, such as furniture and ingredients, were cut into pieces at the bottom bar and at the edge of the right panel. This now works for any list or window that hangs over them
- Fixed: the list of the clock opened far away from the clock in the city

## 1.4.1

- New: game speed up to 8x
- New: speed buttons in missions of the syndicate, from 0.5x to 4x. People, guards, explosions and the countdown change together, and every mission starts at normal speed
- Fixed: a crash or freeze when a mission of the syndicate started ("iso->DeleteAnim"). The original game sometimes failed to pause the restaurants for the mission
- The game speed now also applies to people and cars, not only to the clock
- Fixed: missions inside buildings could not be zoomed out
- Fixed: the frame rate dropped while hints were shown and for some seconds after (since 1.4.0)

## 1.4.0

- New: buttons for the game speed next to the clock, from 0.5x to 4x. Page Up and Page Down do the same, and a click on the number goes back to normal
- New: missions of the syndicate in widescreen and with zoom
- Fixed: furniture and floors could not be placed, which also stopped the tutorial
- Fixed: the arrows of the tutorial were drawn in the wrong place, and the cook's speech bubble was cut off
- Fixed: ingredients carried over a pizza were cut into pieces or disappeared
- Fixed: a crash that could happen at any time, such as in the help or in missions. The original game sometimes stops a sound that it has already unloaded
- Fixed: turning the mouse wheel quickly in the help got stuck, or clicked on the city behind it
- Fixed: the name of the city above the clock was blurry

## 1.3.0

- New: hints next to the pointer show the whole explanation at once, in a wider box, instead of slowly scrolling it through one line. "Full hints at the pointer" in the F10 settings switches it off

## 1.2.0

- New: the mouse wheel scrolls lists and long texts, such as the news and the help
- The city is sharp with every magnifier. The game's small, coarse graphics are only used where they are not enlarged
- The areas next to 4:3 screens are calmer: a dark, soft wash of the colours of the screen instead of a mirrored picture
- The bottom bar keeps its full width behind the news and the help
- Fixed: on menu screens, the picture switched between 4:3 and the full-width bar while the pointer was over the icons (since 1.0.3)
- Fixed: icons that grow under the pointer, and the glow of lit ones, were cut off at the edges
- Fixed: the news page was cut off by the bottom bar
- Fixed: stray letters below long texts that were scrolled

## 1.0.3

- The bottom bar keeps its full width on every menu, so its icons no longer move when you change screens
- Fixed: clicking a building in the full screen view switched the picture to 4:3
- Fixed: a piece of the background showed through the city after zooming out with some magnifiers
- Fixed: message boxes, such as "You don't own any branches!", had parts of the background around them
- Videos are loaded completely before they start, so a slow or busy disk no longer makes them stutter

## 1.1.0

- New: sharp text. Letters are drawn in the full resolution, at the same size and place as before. Switch it off with "Sharp text" on F10
- Fixed: a second mouse pointer appeared while the settings panel was open

## 1.0.2

- Polish Mission CD: people in the game now have the names from the Polish version. Run `make-polish.cmd` again to get them; the mod itself has not changed

## 1.0.1

- Fixed: the mouse pointer jumped when the city was dragged with the right button, and the city did not follow the mouse exactly
- Fixed: the game could move the pointer to a wrong place on other occasions, too
- New: scroll the city by dragging with the middle button, or with W, A, S and D

## 1.0.0

First version.

- Widescreen city and restaurant views, city zoom, adjustable mouse pointer
- 32-bit picture clean-up, on several processor cores
- Up to 240 fps, smooth scrolling, traffic at its own speed
- Settings panel on F10
- Repaired start animation
- Polish 1.02, English, and German + Mission CD versions
- Optional tool that builds a Polish version of the Mission CD
