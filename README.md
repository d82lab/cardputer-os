# .D82 Air for Cardputer

A D82 Air rendszer kis változata **M5Stack Cardputer ADV**-re (a sima Cardputeren is fut).
Logós, szöveg nélküli gyors indulás, utána rögtön az asztal jön.

© 2026 Dudik László · .D82lab · d82lab.hu · info.d82lab@gmail.com
Ingyenes, nem üzleti célú hobbiprojekt.

## Appok

| # | App | Mit tud |
|---|---|---|
| 1 | **Mesh (C6L)** | Meshtastic üzenetküldő Bluetooth-on a C6L node-hoz: csatornák, privát üzenetek, node-lista, PIN-es párosítás. A .D82 Ghostline beépítve. A háttérben is kapcsolódva marad, új üzenetnél jelez, az asztalon olvasatlan-jelvény. |
| 2 | Jegyzet | Szövegszerkesztő, SD-re ment (`/D82/jegyzetek`) |
| 3 | Számológép | `+ - * / ^ ( )`, `sqrt sin cos tan ln log abs pi ans` (a szögek fokban) |
| 4 | Fájlok | SD-böngésző + szövegnézegető |
| 5 | **WiFi** | Hálózatok keresése csatornával és jelerősséggel, csatlakozás, jelszó mentése, automatikus csatlakozás, pontos idő (NTP) |
| 6 | **BLE radar** | A környék Bluetooth-eszközei folyamatos jelerősséggel, gyártónévvel |
| 7 | **IR távirányító** | Samsung TV infra távirányító (be/ki, hangerő, csatorna, forrás, menü, nyilak, OK, Smart Hub) |
| 8 | **Spektrum** | Élő hangspektrum a mikrofonról (FFT, 24 sáv, csúcsjelzés) és vízesés nézet |
| 9 | **Vízmérték** | Buborékos vízmérték a mozgásérzékelővel (IMU), nullázással |
| 0 | Óra | Nagy óra dátummal + stopper (a pontos időt a WiFi-ről vagy a C6L node-ról veszi) |
| – | Kígyó | Játék, rekorddal |
| – | **Mátrix** | Látványdemó (digitális eső .D82 logóval), asztali díszként is |
| – | Beállítások | Fényerő, hangerő, billentyűhang, WiFi és C6L auto-csatlakozás, képernyő-alvás, kép forgatása, rendszerinfó, újraindítás |
| – | Névjegy | Névjegy, Impresszum, ÁSZF |

Az asztal 5×2-es ikonrács (görgethető): mozgó csillagmező a háttérben, csúszó-lélegző kijelölés.

## Gombok

| Gomb | Mit csinál |
|---|---|
| `;` `.` `,` `/` | fel / le / balra / jobbra (szövegmezőben **Fn**-nel) |
| `Enter` | megnyitás / OK |
| `Esc` (bal felső gomb) | vissza (az asztalon semmi) |
| `1`…`9`, `0` | az asztalon gyorsindítás (az első 10 app) |
| Jegyzetben `Ctrl+S` | mentés (kilépéskor magától is ment) |
| Mesh chatben `Opt` + magánhangzó | ékezetes betű (á é í ó ú); `Opt` magában lépteti: o→ó→ö→ő |
| IR távirányítón | `p` be/ki · `s` forrás · `=` `-` hangerő · `m` némít · `]` `[` csatorna · `n` menü · nyilak · `Enter` OK · `Del` vissza · `h` Smart Hub · `x` kilépés |

## Fordítás (semmit nem kell telepíteni)

**A) GitHubon (ajánlott, így ment a Ghostline is):**
1. Hozz létre egy repót (pl. `d82lab/d82air-cardputer`), és töltsd fel bele a mappa tartalmát (a `.github` mappát is).
2. **Actions** fül → a „Build D82 Air” pár perc alatt lefut.
3. A kész bin letölthető az **Artifacts** alól, vagy közvetlenül a `bin` ágról:
   - `D82Air-Cardputer-app.bin` – ez kell az M5Launcherhez
   - `D82Air-Cardputer-merged.bin` – teljes firmware a 0x0 címre (felülírja a Launchert)

**B) A saját gépeden:** dupla katt a `D82Air-Cardputer-Fordito.cmd`-re (Python kell hozzá). A végén felmásolja a bin-t az SD-kártyára is, ha megadod a betűjelét.

## Telepítés

1. `D82Air-Cardputer-app.bin` → SD-kártya.
2. M5Launcher → SD → `D82Air-Cardputer-app.bin` → **Install**.
3. Vissza a Launcherbe: Beállítások → Újraindítás, és induláskor nyomj meg egy gombot.

## C6L

A C6L-en gyári Meshtastic firmware fut (EU_868, a Bluetooth bekapcsolva). Első alkalommal a Mesh appban
válaszd ki a node-ot, és írd be a kijelzőjén látható 6 jegyű PIN-t. Utána indításkor magától csatlakozik.
Egyszerre csak egy eszköz kapcsolódhat hozzá, ezért a telefonos Meshtastic appot zárd be.

## Felhasznált nyílt forrású könyvtárak

M5Unified, M5GFX, M5Cardputer (MIT) · NimBLE-Arduino (Apache-2.0).
A Meshtastic® a Meshtastic LLC védjegye; ez a szoftver független tőlük.
