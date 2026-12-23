# Spolszczenie Pizza Syndicate: Mission CD

Nieoficjalne polskie tłumaczenie niemieckiego dodatku *Mission CD* z dziesięcioma nowymi misjami.

Nie ma tu żadnych plików gry. Skrypt tworzy polską wersję z tego, co już masz, więc potrzebujesz:

- polskiej wersji gry 1.02
- niemieckiej wersji gry z dodatkiem Mission CD

## Instalacja

1. Zrób kopię folderu z niemiecką grą. Skrypt podmieni w niej kilka plików.
2. Uruchom `make-polish.cmd`. Najpierw podaj folder z tą kopią, a potem folder z polską grą.
3. Włóż płytę Mission CD do napędu albo zamontuj jej obraz i uruchom `Pizza_Mission.exe` z folderu z kopią.

Chcesz wrócić do niemieckiej wersji? Uruchom w wierszu poleceń `make-polish.cmd -Undo`.

Głosy, imiona i dotychczasowe teksty pochodzą z twojej polskiej wersji. Nowe filmy i reklamy radiowe są nadal po niemiecku.

## Poprawki

Coś brzmi źle albo jest literówka? Wszystkie nowe teksty są w pliku `texts.txt`. Zgłoś poprawkę w zakładce Issues albo wyślij pull request.

## Prawa autorskie

Nie udostępniaj gotowej, spolszczonej wersji, bo zawiera ona pliki gry. Skrypt jest na licencji MIT, a prawa do gry i jej oryginalnych tekstów mają ich właściciele. To projekt fanowski, niezwiązany z twórcami ani wydawcą gry.

## In English

An unofficial Polish translation of the German Mission CD. The tool contains no game files: it builds the Polish version from your own Polish 1.02 and German Mission CD copies, including the Polish voices and names. Work on a copy of the German folder, run `make-polish.cmd`, and enter both folders. `-Undo` restores the German version. Do not share the finished files; they contain the original game.

The MIT licence covers the tool. `texts.txt` is an unofficial fan translation; the rights in the original texts and the game stay with their owners, and this project is not affiliated with them.
