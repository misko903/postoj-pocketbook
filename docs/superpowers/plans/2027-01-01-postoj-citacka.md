# Čítačka Postoja Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Appka pre PocketBook PB634, ktorá zobrazuje a ukladá články denníka Postoj na čítanie bez siete.

**Architecture:** `src/core` číta HTML a RSS, ukladá články a láme ich na strany; nepozná InkView a má testy. `src/net` sťahuje cez libcurl. `src/ui` kreslí obrazovky a sieťovú prácu púšťa vo vlákne na pozadí.

**Tech Stack:** C++14, InkView (SDK-B288 6.5), libcurl, stb_image, CMake, GitHub Actions.

**Spec:** `docs/superpowers/specs/2027-01-01-postoj-citacka-design.md`

## Global Constraints

- Priestor mien `pj`, program `postoj`, priečinok `applications/postoj/`, spúšťač `applications/Postoj.app`.
- Všetky dáta len v `/mnt/ext1/system/postoj/`. V `applications/` žiadny súbor s príponou knihy (kontrola z `tools/package.sh` Marketu).
- `src/core` nikdy nezahŕňa `inkview.h`.
- Rozhranie len po slovensky. Len Allwinner, žiadny RK3566.
- V obsluhe udalosti InkView sa nečaká na sieť ani disk; `FullUpdate()` nikdy z časovača.
- Každé tlačidlo čítačky má dotykovú náhradu.
- Stiahnutie: najviac 20 článkov, 300 ms medzi požiadavkami, časový limit 20 s. Neoznačené články sa mažú po 14 dňoch.
- User-Agent `postoj-reader/<verzia>`, bez osobných údajov.
- Repozitár je súkromný. Ukážky stránok v testoch sú skrátené a text v nich je vymyslený.
- Zdroje na prevzatie: `M` = `C:/Users/Michal/Claude/pocketbook-market`, `I` = `C:/Users/Michal/Claude/ink-commander`. Tieto priečinky sa nemenia.

## Review Focus

1. Web zmení značky: zoznam vyjde prázdny. Ukáže sa „Postoj zmenil stránku“, uložené články zostanú. (Task 2, 6)
2. Wi-Fi vypadne uprostred sťahovania: hotové články zostanú, nedokončený sa neukáže ako celý. (Task 3, 5)
3. Článok bez textu alebo zamknutý: oznam a QR, nie prázdna strana. (Task 2, 7)
4. Obrázok poškodený alebo obrovský: preskočí sa, text pokračuje. (Task 4, 5)
5. Zmena písma uprostred článku: zostane to isté miesto, nie to isté číslo strany. (Task 4, 7)

---

### Task 1: Kostra, ktorá sa zostaví

**Files:**
- Create: `CMakeLists.txt`, `.github/workflows/build.yml`, `tools/package.sh`, `assets/Postoj.app`, `assets/icon.bmp`, `assets/icon_f.bmp`, `tools/make_icon.py`, `.gitignore`
- Create: `src/ui/main.cpp`, `tests/test.h`, `tests/test_main.cpp`, `tests/test_fsutil.cpp`
- Copy: `src/core/fsutil.*`, `src/core/qr.*` z `M`; `tools/simulator/*` z `I`

**Interfaces:**
- Produces: `readFile`, `writeFileAtomic`, `fileExistsOnDisk`, `removeFile`, `makeDirs`, `isDir`, `listSubdirs`, `makeQr(const std::string&, QrCode&)`, všetko v `pj`; makrá `TEST`, `CHECK`, `CHECK_EQ`; definície `PJ_VERSION`, `PJ_STORAGE` (predvolene `/mnt/ext1`).

- [ ] **Step 1:** Test `atomic_write_replaces`: po dvoch `writeFileAtomic(p, "a")` a `(p, "b")` vráti `readFile` hodnotu `b` a `p + ".tmp"` neexistuje.
- [ ] **Step 2:** Skopíruj súbory, premenuj `mk`/`ic` na `pj`, CMake podľa `I` bez vetvy RK3566 a s `curl`.
- [ ] **Step 3:** `Postoj.app` nastaví `GLIBC_TUNABLES` ako `I/assets/InkCommander.app` a spustí `/mnt/ext1/applications/postoj/postoj`. Ikona: vlastný motív novín, nie logo Postoja.
- [ ] **Step 4:** Workflow s tromi súbežnými úlohami: `tests`, `screens` (simulátor, snímky ako artefakt), `device` (SDK z vyrovnávacej pamäte ako v `M`, balík `postoj-pocketbook`).
- [ ] **Step 5:** Commit, push, `gh run watch --exit-status`. Očakávané: všetky tri úlohy zelené, v balíku je `applications/Postoj.app` a `applications/postoj/postoj`.

### Task 2: Čítanie RSS, rubrík a článkov

**Files:**
- Create: `src/core/html.h/.cpp` (entity, hľadanie prvkov), `src/core/postoj.h/.cpp`
- Test: `tests/test_postoj.cpp`, `tests/data/{rss.xml,section.html,newscast.html,article.html,short.html,locked.html}`

**Interfaces:**
```cpp
struct Item { int id = 0; std::string url, kicker, title, author, image; std::time_t time = 0; };
enum class Kind { Para, Heading, Quote, Bullet, Image, Caption, Note };
struct Run { std::string text; bool bold = false, italic = false; };
struct Block { Kind kind; std::vector<Run> runs; std::string image; };
struct Article { Item item; std::string lead; std::vector<Block> blocks; bool locked = false; };
struct Section { const char* name; const char* url; enum Type { Rss, List, News } type; };
const std::vector<Section>& sections();                       // 8, v poradí zo zadania
std::string decodeText(const std::string& html);              // entity, zlúčené medzery, bez značiek
std::vector<Item> parseRss(const std::string& xml);
std::vector<Item> parseSection(const std::string& html);      // listing-article aj shortnews-article
std::vector<Item> parseNews(const std::string& html);
std::vector<Item> mergeNewest(std::vector<Item> a, const std::vector<Item>& b);  // bez dvojíc, najnovšie prvé
bool parseArticle(const std::string& html, Article& out);     // false: nie je to článok
```

- [ ] **Step 1:** Testy s hodnotami z ukážok:
  - `decodeText("Kampa&#328; &bdquo;&aacute;&ldquo;&nbsp;x")` je `Kampaň „á“ x` (nbsp zostáva ako U+00A0).
  - RSS: id z `/205417/…`, `time` pre `Fri, 01 Jan 2027 11:42:52 +0100` je `1798800172`.
  - Rubrika: `kicker` „Pohľad z Moskvy“, `title` bez neho, autor „Jiří Just“, obrázok `…/list.webp`; odporúčané články v `listing-article--content--recommended` a dvojice sa vynechajú.
  - Článok: poradie `Para, Heading, Image, Caption, Quote, Bullet`, tučné úseky, `iframe` dá `Note` „Video je len na webe“, skripty a päta chýbajú.
  - Krátka správa bez `<h1>`: titulok z `headline`.
  - Neprázdny `cr0wdfundingToolbox-locked` alebo žiadny odsek: `locked == true`.
  - `<html></html>`: zoznamy prázdne, `parseArticle` vráti `false`. Odseknuté HTML v polovici značky nespadne.
- [ ] **Step 2:** Push, test zlyhá na chýbajúcich funkciách.
- [ ] **Step 3:** Implementuj jedným prechodom cez značky, bez regulárnych výrazov (`std::regex` je na čítačke pomalý).
- [ ] **Step 4:** Push, `tests` zelené. Potom lokálne porovnaj počty so živým webom: skript stiahne 8 rubrík súbežne a vypíše počty `<article>`.

### Task 3: Ukladanie článkov

**Files:** Create `src/core/store.h/.cpp`; Test `tests/test_store.cpp`

**Interfaces:**
```cpp
class Store {
public:
    explicit Store(std::string root);                         // PJ_STORAGE "/system/postoj"
    bool save(const Article& a, std::time_t now);             // zapíše sa až ako celok
    bool load(int id, Article& out) const;
    bool has(int id) const;
    std::string imagePath(const std::string& url) const;      // root/images/<hash>, bez prípony
    bool keep(int id, bool on); bool kept(int id) const;
    std::vector<Item> all(bool keptOnly) const;               // najnovšie prvé
    void setPlace(int id, int block, int offset); void place(int id, int& block, int& offset) const;
    bool saveList(int section, const std::vector<Item>& items); std::vector<Item> list(int section) const;
    int cleanUp(std::time_t now);                             // vráti počet zmazaných
    int fontSize() const; void setFontSize(int step);         // 0..4, predvolene 2
};
```

- [ ] **Step 1:** Testy: uloženie a načítanie vráti rovnaké bloky vrátane `\t`, `\n` a prázdnych textov; poškodený súbor dá `load == false`; `cleanUp` zmaže článok starý 14 dní a 1 s, nechá 13-dňový a označený 100-dňový; zmaže len obrázky, ktoré nepoužíva žiadny zostávajúci článok; `saveList` s prázdnym zoznamom neprepíše starý a vráti `false`.
- [ ] **Step 2:** Push, zlyhá. **Step 3:** Implementuj, formát s dĺžkou pred každým poľom, zápis cez `writeFileAtomic`. **Step 4:** Push, zelené, commit.

### Task 4: Lámanie na strany a obrázky

**Files:** Create `src/core/layout.h/.cpp`, `src/core/image.h/.cpp`, `third_party/stb_image.h` (z `abs-pocketbook/src/vendor`); Test `tests/test_layout.cpp`, `tests/test_image.cpp`

**Interfaces:**
```cpp
enum class Face { Regular, Bold, Italic, Heading, Small };
using Measure = std::function<int(const std::string&, Face)>;
struct Metrics { int width, height, line, headingLine, smallLine, gap; };
struct Piece { int x, y; Face face; std::string text, image; int w = 0, h = 0; };
struct Page { int block = 0, offset = 0; std::vector<Piece> pieces; };   // kde strana začína v texte
using ImageSize = std::function<bool(const std::string& url, int& w, int& h)>;
std::vector<Page> paginate(const Article&, const Metrics&, const Measure&, const ImageSize&);
int pageOf(const std::vector<Page>&, int block, int offset);
struct Gray { int w = 0, h = 0; std::vector<unsigned char> px; };
bool decodeGray(const std::string& jpeg, int maxW, int maxH, Gray& out);
```

- [ ] **Step 1:** Testy s meraním 10 bodov na znak: nič nepresahuje `width` ani `height`; spojený text strán sa rovná textu článku; slovo dlhšie než riadok sa rozdelí po celých znakoch UTF-8; jednoznakové predložky (`v`, `s`, `z`, `k`, `o`, `u`, `a`, `i`) nezostanú na konci riadka; nadpis nie je posledný na strane; obrázok vyšší než strana sa zmenší; neznámy obrázok sa vynechá; po zmene metrík ukáže `pageOf` stranu s rovnakým miestom. `decodeGray`: progresívny JPEG prejde, odseknutý a súbor nad 40 Mpx vrátia `false`.
- [ ] **Step 2:** Push, zlyhá. **Step 3:** Implementuj; veľkosť over cez `stbi_info_from_memory` ešte pred dekódovaním. **Step 4:** Push, zelené, commit.

### Task 5: Sťahovanie

**Files:** Copy `src/net/http.*` a `assets/cacert.pem` z `M`; Create `src/core/fetch.h/.cpp`; Test `tests/test_fetch.cpp`

**Interfaces:**
```cpp
using Get = std::function<bool(const std::string& url, std::string& body, std::string& err)>;
enum class Outcome { Ok, Offline, Changed, Cancelled };
struct Status { std::atomic<int> done{0}, total{0}; std::atomic<bool> cancel{false}; };
Outcome fetchSection(const Get&, int section, int page, std::vector<Item>& out);
Outcome fetchArticle(const Get&, Store&, const Item&, std::time_t now, Article& out);   // aj obrázky
Outcome fetchMany(const Get&, Store&, std::vector<Item>, std::time_t now, Status&, std::function<void()> pause);
```

- [ ] **Step 1:** Testy s falošným `Get`: Najnovšie volá oba RSS, a keď jeden zlyhá, ukáže druhý; stránka 2 pridá `?page=2`; 200 bez článkov je `Changed`; výpadok pri treťom z piatich nechá dva uložené a vráti `Offline`; zrušenie vráti `Cancelled`; chybný obrázok nezastaví článok; už uložený článok sa nesťahuje; z 25 sa stiahne 20; `pause` sa volá medzi článkami.
- [ ] **Step 2:** Push, zlyhá. **Step 3:** Implementuj. **Step 4:** Push, zelené, commit.

### Task 6: Obrazovka zoznamu

**Files:** Create `src/ui/app.h/.cpp`, `src/ui/icons.*` (z `I`), `tools/simulator/scripts/list.txt`; Modify `src/ui/main.cpp`

**Interfaces:**
- Consumes: `sections`, `Store`, `fetchSection`, `fetchMany`.
- Produces: `class Ui { int onEvent(int, int, int); void openArticle(const Item&); }`, vlákno na pozadí `void run(std::function<void()> work, std::function<void()> finish)`.

```
┌────────────────────────────────┐
│ Postoj              ⭳  ★  ⋯   │  stiahnuť, uložené, ponuka
│ Najnovšie│Aktuálne│Politika│ › │
├────────────────────────────────┤
│ ▒▒▒▒  Pohľad z Moskvy          │
│ ▒▒▒▒  Fico a moskovský cirkus  │
│       Jiří Just · dnes 10:15 ✓ │  ✓ = je v čítačke
├────────────────────────────────┤
│ ‹            2 / 5           › │
└────────────────────────────────┘
```

- [ ] **Step 1:** Skript simulátora: štart, rubrika Politika, ďalšia strana, stiahnutie, uložené, tmavý režim, bez siete; po každom kroku `shot`.
- [ ] **Step 2:** Implementuj. Najprv sa ukáže uložený zoznam, potom sa obnoví. Ponuka: Obnoviť, Veľkosť písma, Podporiť Postoj (QR), O appke (verzia). Texty chýb: „Bez pripojenia. Ukazujem uložené články.“ a „Postoj zmenil stránku, appku treba opraviť.“
- [ ] **Step 3:** Push, stiahni snímky z úlohy `screens`, každú pozri. Očakávané: nič neorezané, slovenské znaky v poriadku, bez siete vidno uložené články. Commit.

### Task 7: Obrazovka článku

**Files:** Create `src/ui/reader.h/.cpp`, `tools/simulator/scripts/article.txt`; Modify `src/ui/app.*`

**Interfaces:** Consumes: `paginate`, `pageOf`, `decodeGray`, `Store::setPlace/place`, `makeQr`. Produces: `class Reader { void open(const Article&); void turn(int step); void setFont(int step); void draw(); }`.

- [ ] **Step 1:** Skript: článok s obrázkom, tri strany dopredu, jedna späť tlačidlom, väčšie písmo, označenie hviezdičkou, zavretie a otvorenie, zamknutý článok.
- [ ] **Step 2:** Implementuj. Ľavá tretina späť, zvyšok dopredu; hore späť, `A−`, `A+`, hviezdička; dole strana a počet. Otočenie strany cez `PartialUpdate`, každé desiate cez `FullUpdate`. Zamknutý článok: „Tento článok je dostupný len na webe Postoja.“ a QR s jeho adresou.
- [ ] **Step 3:** Push, pozri snímky. Očakávané: po zmene písma vidno to isté miesto, po opätovnom otvorení tá istá strana. Commit.

### Task 8: Skúška na PB634

**Files:** Create `README.md` (po slovensky: inštalácia, kde je záznam, čo robiť, keď Postoj zmení stránku)

- [ ] **Step 1:** Stiahni balík z posledného zeleného behu, over architektúru ARM a že v ňom nie je súbor s príponou knihy.
- [ ] **Step 2:** Michal pripojí čítačku; po jeho súhlase skopíruj `applications/` do jej úložiska.
- [ ] **Step 3:** Michal skúsi: zoznam, článok, stiahnutie, čítanie s vypnutou Wi-Fi, tmavý režim, tlačidlá, reštart. Očakávané: žiadne nové „knihy“ na hlavnej stránke.
- [ ] **Step 4:** Oprav nájdené, doplň README, commit.
