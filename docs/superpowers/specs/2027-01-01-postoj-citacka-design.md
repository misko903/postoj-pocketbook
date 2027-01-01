# Čítačka Postoja pre PocketBook: návrh

Stav: smer schválil Michal 1. 1. 2027 („Zatiaľ len pre mňa“). Body označené *(moja voľba)* doplnil Claude.

## Zámer

Čítať denník Postoj na papierovom displeji PocketBooku namiesto mobilu, aj bez Wi-Fi. Appka je len pre Michala a jeho PB634. Do Marketu teraz nejde.

## Čo appka robí

- **Najnovšie:** titulok, autor, čas a malý obrázok. Zdroj je RSS hlavného webu a Sveta kresťanstva, spojené a zoradené podľa času.
- **Rubriky hore:** Najnovšie, Aktuálne, Politika, Komentáre, Spoločnosť, Rodina, Kultúra, Svet kresťanstva. Na konci zoznamu je „Ďalšie články“, ak rubrika stránkuje.
- **Článok:** titulok, autor, dátum, perex, text, medzititulky, citáty, zoznamy, čiernobiele obrázky s popismi. Bez reklám a odporúčaní. Namiesto videa je riadok „Video je len na webe“.
- **Listovanie:** ťuknutím na pravú alebo ľavú časť a tlačidlami. Päť veľkostí písma, voľba sa pamätá. Zapamätá sa aj strana v článku.
- **Offline:** „Stiahnuť na čítanie“ uloží najviac 20 článkov z otvorenej rubriky aj s obrázkami, s priebehom a možnosťou zrušiť. *(počet: moja voľba)*
- **Uložené:** článok sa dá označiť. Neoznačené sa zmažú 14 dní po stiahnutí, označené nikdy. *(14 dní: moja voľba)*
- **Podpora redakcie:** QR kód na `https://podpora.postoj.sk`.
- **Tmavý režim** podľa čítačky.

## Čo nerobí

Prihlásenie, diskusie, videá, podcasty, notifikácie, vyhľadávanie, iné jazyky než slovenčina, aktualizácia z appky, program pre čítačky s RK3566. *(posledné tri: moja voľba, lebo je len pre PB634)*

## Čo by bolo zlyhanie

- Appka zaradí svoje súbory medzi knihy v čítačke.
- Bez siete alebo po zmene webu zmiznú už stiahnuté články.
- Článok sa ukáže neúplný a appka to nepovie.
- Appka zaťažuje web Postoja: sťahuje sa len na pokyn používateľa, po jednom, s prestávkou 300 ms.

## Overené fakty (1. 1. 2027)

- `https://www.postoj.sk/rss` a `https://svetkrestanstva.postoj.sk/rss` dávajú po 10 položiek.
- Rubrika má asi 13 vlastných článkov na stránku (`<article>` v `#content-body`), ďalšie sú na `?page=2`. Čas v zozname nie je.
- `/aktualne` má iné značky: `newscast-article`, čas v `data-created-at`.
- Text článku je v `div.article-detail-content`, končí pred `article-detail-footer`. Krátke správy nemajú `<h1>`, titulok je v JSON-LD `headline`. Čas je v `datePublished`.
- Obrázky prichádzajú ako JPEG, aj progresívny, aj keď sa adresa končí na `.webp`.
- V 14 vyskúšaných článkoch zo 6 rubrík bol text celý a prvok `cr0wdfundingToolbox-locked` prázdny. Web ho plní až skriptom v prehliadači. Ak by server poslal prvok naplnený alebo článok bez textu, appka ukáže oznam a QR kód na článok; nič neobchádza.

## Cesty, ktoré sme zvážili

| Cesta | Za | Proti |
|---|---|---|
| **Natívna appka (vybraná)** | číta sa priamo v čítačke, základ je v hotových appkách | závisí od podoby webu |
| Denný EPUB z počítača | najmenej práce | treba ho zakaždým dostať do čítačky |
| Zásuvný modul KOReadera | jednoduchšie vykresľovanie | treba KOReader, nevyzerá ako ostatné appky |

## Ako

- C++14 a InkView, rozdelenie ako v Ink Commanderi: `src/core` bez InkView a s testami, `src/net`, `src/ui`.
- Z Marketu sa preberie HTTP klient, QR kód, súborové funkcie a tmavý režim; z Ink Commandera kostra, ikony a simulátor.
- Dáta, obrázky a záznam sú v `/mnt/ext1/system/postoj/`, lebo `system/` sa medzi knihy neindexuje.
- V počítači nie je prekladač, Docker ani WSL. Preto sa testuje a zostavuje v GitHub Actions ako pri ostatných appkách, v **súkromnom** repozitári.
