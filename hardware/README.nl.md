# Piepr bouwen

Nederlands · [English](README.md)

Hier vind je alles om je eigen Piepr te bouwen: welke onderdelen je nodig hebt, hoe je
ze aansluit en hoe je onderweg controleert of alles klopt. Trek er een avond voor uit,
met een soldeerbout en een multimeter binnen handbereik.

![Aansluitschema](wiring-diagram.nl.svg)

Heb je geen zin om een kabel door te knippen en draden uit te zoeken? Dan is er ook een
kleine [printplaat](pcb) voor dezelfde onderdelen en één weerstand extra, waar een gewone
RJ12-kabel zo in past (de beschrijving is in het Engels).

## 1. Onderdelen

Voor één Piepr heb je ongeveer €5,36 aan onderdelen nodig. Weerstanden, diodes en
krimpkous koop je per zakje, dus je eerste bestelling bij AliExpress komt uit op
ongeveer €16 inclusief verzending. Je houdt dan onderdelen over voor een volgende Piepr.
De prijzen zijn van 27 november 2026 (Nederland). Links verdwijnen en prijzen
veranderen, maar met de zoekterm vind je het onderdeel altijd terug.

| Onderdeel | Per Piepr | Waar te koop | Zoekterm |
|---|---|---|---|
| ESP32-C3 SuperMini (niet de "Plus") | €3,79 | [AliExpress](https://www.aliexpress.com/item/1005006860780404.html) | `ESP32-C3 SuperMini` |
| RJ12-kabel **6P6C** (met alle 6 aders); je gebruikt de helft van een kabel van 1 m | €1,48 | [AliExpress, variant BK1-1M](https://www.aliexpress.com/item/1005005985195084.html) | `RJ12 6P6C cable` |
| Weerstand van **2,2 kΩ**, 1/4 W (alles van 1 tot 4,7 kΩ werkt ook) | €0,02 | [AliExpress, variant 2.2K](https://www.aliexpress.com/item/1005005669886834.html) | `2.2K 1/4W resistor` |
| Krimpkous, 2 mm en 3 mm | €0,05 | [AliExpress](https://www.aliexpress.com/item/1005008123196951.html) | `heat shrink kit` |
| 2 × Schottky-diode **1N5819** (DO-41) | €0,02 | [AliExpress](https://www.aliexpress.com/item/32886942865.html) | `1N5819 DO-41` |
| Totaal | €5,36 | | |
| USB-kabel (USB-A naar USB-C) en een USB-lader van 5 V | | die heb je waarschijnlijk nog liggen | `5V USB charger` |
| Eventueel: condensator van 470 µF | | alleen nodig als een DSMR 5-meter het bordje van stroom voorziet | `470uF 16V capacitor` |

Neem een kabel van **USB-A naar USB-C**. Veel SuperMini-klonen starten niet op aan een
lader met een kabel van USB-C naar USB-C (PD). Elke lader van 5 V is sterk genoeg: het
bordje gebruikt ongeveer 0,08 A, en nooit meer dan ongeveer 0,12 A.

Aan gereedschap heb je nodig: een soldeerbout, een multimeter (met piepstand en
gelijkspanning), een striptang, en een aansteker of heteluchtpistool voor de krimpkous.

---

## 2. Aansluitingen

Je kijkt van boven op het bordje, met de **USB-C-aansluiting naar boven**. De rij rechts
is dan `5V, G, 3.3, 4, 3, 2, 1, 0`, precies zoals het op het bordje staat.

| P1-pin | Wat het is | Onderdeel ertussen | → Aansluiting op het bordje |
|---|---|---|---|
| 1 | +5 V uit de meter (tot 250 mA bij DSMR 5, 100 mA bij DSMR 4) | **1N5819**, streepje → bordje | 5V |
| 2 | Data Request (moet op 5 V staan) | | 5V |
| 3 | Data-GND | | G |
| 4 | niet gebruikt | | kort afknippen en isoleren |
| 5 | Data (geïnverteerd, open collector) | | **4** (GPIO4) |
| 6 | Voedings-GND | **1N5819**, streepje → kabel | G |
| | **Pull-upweerstand van 2,2 kΩ** | | **3.3 ↔ 4** (die zitten naast elkaar) |

Een Belgische meter gedraagt zich in deze gids als een DSMR 5-meter: 5 V op pin 1 en
elke seconde een telegram.

Gebruik GPIO2, GPIO8 en GPIO9 niet. Dat zijn strapping-pinnen: ze bepalen hoe het bordje
opstart. GPIO8 is bovendien het lampje en GPIO9 de BOOT-knop.

### XIAO ESP32-S3

Met een XIAO ESP32-S3 (niet de "Sense" of de "Plus") werkt het precies zo, met dezelfde
onderdelen en dezelfde stappen. Zet wel de antenne erop voordat je hem aanzet. Waar deze
gids een aansluiting van de SuperMini noemt, gebruik je de aansluiting van de XIAO die
eronder staat:

| SuperMini | 5V | G | 3.3 | 4 |
|---|---|---|---|---|
| **XIAO ESP32-S3** | **5V** | **GND** | **3V3** | **D10** (GPIO9) |

Het statuslampje is het oranje lampje; het rode laadlampje gaat na ongeveer 30 seconden
uit.

---

## 3. Bouwen

### Stap 1: Uitzoeken welke draad bij welke pin hoort (de belangrijkste stap)
De kleuren van de draden zijn bij elke kabel anders, dus daar kun je niet op vertrouwen.
Houd de stekker zo vast: **de contacten naar je toe, het lipje aan de achterkant en de
kabel naar beneden**. Pin 1 zit dan **links** (vergelijk het ook even met de foto van de
verkoper). Zet je multimeter op de piepstand en zoek bij elk contact de losse draad die
erbij hoort.

![Pin 1 vinden](step-1-find-pin-1.nl.svg)

| P1-pin | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| kleur van de draad | | | | | | |

### Stap 2: Meten aan de meter
Steek de stekker in je meter en zorg dat de losse draadeinden elkaar niet raken. Zet de
multimeter op gelijkspanning en houd de rode meetpen steeds op de pin die als eerste
genoemd wordt:
- Pin 1 tegen pin 6: ongeveer **+5 V**. Meet je **−5 V**, dan zitten de draden in
  spiegelbeeld: je hield de stekker bij stap 1 andersom. Doe die stap dan opnieuw. Sluit
  het bordje nooit aan met gespiegelde draden, want daarmee kun je de meter beschadigen.
  Meet je bij een DSMR 4-meter 0 V? Dan kun je gewoon verder: het bordje krijgt zijn
  stroom via USB.
- Pin 5 tegen pin 3: ongeveer 0 V. Dat is normaal zolang de pull-upweerstand er nog niet
  op zit.

Haal de stekker weer uit de meter voordat je gaat solderen.

### Stap 3: De weerstand
Soldeer de weerstand **tussen de aansluitingen 3.3 en 4**. Welke kant je op soldeert
maakt niet uit. Laat in het gaatje van 4 wat ruimte over voor de datadraad, of soldeer ze
er allebei bovenop. Zijn de pootjes lang, schuif er dan een stukje krimpkous omheen.

### Stap 4: De diodes in de draden van pin 1 en pin 6
**In de draad van pin 1 wijst het streepje naar het bordje. In de draad van pin 6 is
het precies andersom: daar wijst het streepje naar de P1-draad.** Schuif eerst krimpkous
van 3 mm over de draad. Na het solderen schuif je die over de diode en krimp je hem
vast. De diode in de draad van pin 6 zorgt ervoor dat er niets stukgaat als de draden
toch in spiegelbeeld blijken te zitten.

![Richting van de diodes](step-4-diode.nl.svg)

### Stap 5: De draden aan het bordje
Houd het aansluitschema bovenaan deze pagina erbij.
- **5V:** pin 2, samen met de streepjeskant van de diode van pin 1
- **G:** pin 3, samen met de kant zonder streepje van de diode van pin 6
- **4:** pin 5 (naast het pootje van de weerstand)
- **Pin 4:** kort afknippen en krimpkous eromheen

### Stap 6: Alles nameten voordat er spanning op komt (er is nog niets aangesloten)
| Wat je meet | Wat je moet zien |
|---|---|
| 3.3 ↔ 4 | ≈ 2,2 kΩ |
| 5V ↔ G | geen piep |
| 3.3 ↔ G | geen piep |
| 4 ↔ 5V | geen piep |
| pin 5 van de stekker ↔ aansluiting 4 | piep |
| pin 2 van de stekker ↔ 5V | piep |
| pin 3 van de stekker ↔ G | piep |
| pin 1 van de stekker → 5V (diodestand, rode meetpen op pin 1) | ~0,2–0,3 V; andersom: OL |
| G → pin 6 van de stekker (diodestand, rode meetpen op G) | ~0,2–0,3 V; andersom: OL |

### Stap 7: Zet de firmware erop voordat je de meter aansluit
[Installeer de firmware vanuit je browser](https://piepr.nl/installeren/), of bouw hem
zelf met de [firmwaregids](../firmware/README.md) (in het Engels). Zolang er geen meter
is aangesloten, staat er elke minuut `p1: last 60s: ok 0 …` in het logboek. Dat hoort zo.

### Stap 8: Aansluiten op de meter
1. Steek de RJ12-stekker in de P1-poort van je meter. Bij de E350 zit die onder het
   klepje "P1 ▼" en steek je de stekker er van onderaf in.
2. Sluit het bordje aan op een USB-lader en stel wifi in op je telefoon (zie
   [Piepr gebruiken](../README.nl.md#piepr-gebruiken)).
3. Bij een DSMR 4-meter komt er elke 10 seconden een telegram binnen, bij DSMR 5 elke
   seconde. De gasstand wordt elk uur bijgewerkt (DSMR 4) of elke 5 minuten (DSMR 5).
   Heb je geen zonnepanelen, dan blijft *teruggeleverde energie* op 0 staan.

### Later een ander wifi-netwerk instellen
Houd **BOOT** ongeveer 5 seconden ingedrukt, tot het lampje dubbel knippert. Piepr start
dan opnieuw op en zet het netwerk `Piepr-Setup` weer aan. Meer daarover lees je in de
[firmwaregids](../firmware/README.md) (in het Engels).

---

## 4. Problemen oplossen

| Wat je ziet | Wat je kunt doen |
|---|---|
| Er komt geen data binnen | Controleer of pin 2 op 5 V zit, of de juiste draad op aansluiting 4 zit en of de pull-upweerstand erop zit. Zijn de kleuren misschien verwisseld? Doe dan stap 1 opnieuw |
| Hoge aantallen bij `crc` of `uart errors` in het logboek | Controleer de weerstand van 2,2 kΩ en de datadraad op aansluiting 4 |
| De wifi valt weg (RSSI slechter dan −80 dBm) | Het signaal bij de meter is te zwak. Zet een wifi-versterker of accesspoint dichterbij, of soldeer een draad van 31 mm aan de antenne van het bordje |
| Je computer ziet het bordje niet via USB | Gebruik je een kabel die ook data doorgeeft? Zit je op Linux in de groep `dialout`? Helpt dat niet, houd dan BOOT ingedrukt, druk kort op RST en laat BOOT weer los |
| Het bordje start zomaar opnieuw op | De lader is te zwak. Krijgt het bordje zijn stroom van een DSMR 5-meter, zet dan een condensator van 470 µF tussen 5V en G |

## Veiligheid
- De P1-poort werkt op laagspanning en is gescheiden van het lichtnet. Je komt dus niet
  in de buurt van 230 V.
- **Verbreek nooit de zegels van je meter.** Het klepje van de P1-poort is niet
  verzegeld; dat mag je gewoon openen.
- Zet nooit een gewone draad tussen 3.3 en 4, alleen de weerstand.
- De pinnen van het bordje kunnen maximaal 3,3 V hebben. De datadraad (pin 5) mag daarom
  nooit aan 5V komen.

## Bron
De pinindeling en de signalen van de P1-poort komen uit de *DSMR P1 Companion Standard*
(Netbeheer Nederland).
