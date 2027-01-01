# Čítačka Postoja pre PocketBook

Neoficiálna appka na čítanie [denníka Postoj](https://www.postoj.sk) na čítačke PocketBook PB634 (Verse Pro), aj bez Wi-Fi. Je len na osobné použitie, s redakciou nie je spojená. Články patria Postoju, ak ti dávajú zmysel, [podpor ho](https://podpora.postoj.sk).

## Inštalácia

1. Na GitHube v *Actions* otvor posledný zelený beh a stiahni `postoj-pocketbook`.
2. Pripoj čítačku káblom a skopíruj priečinok `applications` do koreňa jej úložiska.
3. Odpoj ju. Appka **Postoj** je medzi aplikáciami.

## Ovládanie

- Hore sú rubriky. Šípka nadol stiahne najviac 20 článkov z otvorenej rubriky, hviezdička ukáže, čo je v čítačke.
- V článku sa listuje ťuknutím (ľavá tretina späť, zvyšok dopredu) alebo tlačidlami. `A−` a `A+` menia písmo.
- Články bez hviezdičky sa zmažú 14 dní po stiahnutí, pri zatvorení appky.

## Keď niečo nejde

- Záznam je v `system/postoj/postoj.log`. Tam sú aj všetky dáta, zmazaním priečinka `system/postoj` začneš odznova.
- „Postoj zmenil stránku“: web má iné značky, treba upraviť `src/core/postoj.cpp`.

## Vývoj

- Testy: `tools/test.sh` (Windows, `pip install ziglang`) alebo `cmake -B build && cmake --build build && ./build/tests`.
- Obrazovky v počítači: `tools/simulator/` s vymyslenými článkami; snímky sú pri každom behu v *Actions*.
- `src/core` nepozná InkView a má testy, `src/net` sťahuje, `src/ui` kreslí.

Simulátor pochádza z [POCKETBOOK-APPS](https://github.com/eVersor-HN/POCKETBOOK-APPS) (MIT), `stb_image` je public domain, ikony na obrazovkách a QR kód sú z PB Community Market. Ikona appky je z Google Play a patrí Postoju.

Kód je pod licenciou GPL-3.0 (`LICENSE`), časti od iných sú v `THIRD-PARTY-LICENSES`.
