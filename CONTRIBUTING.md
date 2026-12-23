# Contributing

Polish and English are both fine.

## Reporting a bug

Open an issue and include:

- the version of the game and the size of `Pizza.exe` or `Pizza_Mission.exe` in bytes
- your Windows version, graphics card and screen resolution
- what you did, what happened and what you expected; a screenshot helps
- `pizza-modern.log`: set `log=1` in `pizza-modern.ini` and repeat the problem

Check whether it also happens without the mod's `dsound.dll`. If so, it probably comes from the game or from cnc-ddraw.

## Other versions of the game

Each version needs its own row of addresses in `k_builds` (`src/game.c`). An unknown version is not patched. Report its file size and language, or add the addresses yourself; [docs/NOTES.md](docs/NOTES.md) explains what they mean and how the existing ones were found.

## Code

1. Put a 32-bit MinGW `gcc` on `PATH`, for example [w64devkit](https://github.com/skeeto/w64devkit) x86, and run `build.cmd`. It should build without warnings.
2. Copy `build\dsound.dll` into the game folder and test in the city, a menu and a restaurant, at more than one zoom level.
3. Open a pull request that does one thing, and say which versions of the game you tested.

Keep to plain C and the Windows API, and check the original bytes before patching an address. Update `docs/NOTES.md` when you learn something new about the game.

## Translation

Corrections to the Polish Mission CD go into `polish-mission/texts.txt`. Keep codes such as `%d` and `\n` in the same order.

## Never add

Game files, executables, extracted graphics, sounds or texts, disc images, links to pirated copies, or ways around the CD check.

By contributing you agree that your work is published under the [MIT license](LICENSE), and confirm that you have the right to submit it.
