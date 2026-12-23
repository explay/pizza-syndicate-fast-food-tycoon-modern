# Pizza Syndicate Mission CD po polsku

Nieoficjalne spolszczenie dodatku *Mission CD*. Znamy tylko jego niemieckie wydanie.

To narzędzie nie zawiera plików gry. Składa polską wersję z dwóch gier, które musisz mieć: polskiej 1.02 oraz niemieckiej z Mission CD. Teksty dziesięciu nowych misji (`texts.txt`) to nowe tłumaczenie, reszta pochodzi z twojej polskiej wersji.

1. Skopiuj folder niemieckiej gry. Narzędzie zmienia pliki w tej kopii.
2. Uruchom `make-polish.cmd` i podaj oba foldery.
3. Uruchom `Pizza_Mission.exe`. Gra nadal wymaga płyty Mission CD w napędzie.

Oryginalne pliki zostają jako `*.german`. Przywraca je `make-polish.cmd -Undo`. Nowe filmy i reklamy radiowe pozostają po niemiecku.

Nie udostępniaj gotowych plików: zawierają oryginalną grę.

Licencja MIT obejmuje samo narzędzie. Gra i jej teksty należą do właścicieli praw, z którymi ten projekt nie jest związany. Poprawki do tłumaczenia są mile widziane: wystarczy zgłoszenie (issue) z numerem linii w `texts.txt`.

## In English

An unofficial Polish translation of the German Mission CD. The tool contains no game files: it builds the Polish version from your own Polish 1.02 and German Mission CD copies. Work on a copy of the German folder, run `make-polish.cmd`, and enter both folders. `-Undo` restores the German version. Do not share the finished files; they contain the original game.

The MIT licence covers the tool. `texts.txt` is an unofficial fan translation; the rights in the original texts and the game stay with their owners, and this project is not affiliated with them.
