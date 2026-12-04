<p align="center">
  <img src="assets/banner.nl.svg" alt="Piepr: je slimme meter, live op je eigen netwerk" width="100%">
</p>

<p align="center">
  <a href="https://github.com/ViezeVingertjes/piepr/actions/workflows/ci.yml"><img alt="Build" src="https://img.shields.io/github/actions/workflow/status/ViezeVingertjes/piepr/ci.yml?branch=main&label=build&labelColor=0E2236"></a>
  <a href="https://github.com/ViezeVingertjes/piepr/releases/latest"><img alt="Nieuwste versie" src="https://img.shields.io/github/v/release/ViezeVingertjes/piepr?label=release&labelColor=0E2236&color=FFC21A"></a>
  <a href="LICENSE"><img alt="Licentie: MIT" src="https://img.shields.io/badge/license-MIT-FFC21A?labelColor=0E2236"></a>
</p>

<p align="center"><a href="https://piepr.nl">piepr.nl</a> · Nederlands · <a href="README.md">English</a></p>

**Piepr** is een klein open-source apparaatje waarmee je zelf je slimme meter uitleest.
Je steekt hem in de P1-poort van je meter, verbindt hem via je telefoon met je wifi, en
vanaf dat moment zie je thuis precies wat je aan stroom en gas verbruikt. Als je weet wat
je verbruikt, zie je ook waar je kunt besparen. Je hebt er geen app, geen account en geen
cloud voor nodig: je metingen blijven op je eigen netwerk.

- Werkt met Nederlandse en Belgische slimme meters
- Heeft een eigen statuspagina op `http://piepr.local`. Daar zie je wat je op dit moment
  verbruikt, je meterstanden en of Piepr je meter goed uitleest
- Laat zien wat je vandaag, deze week en deze maand hebt verbruikt aan stroom en gas, in
  cijfers en in staafjes per kwartier, uur en dag. Piepr onthoudt dat zelf, drie maanden
  lang: je hebt er geen ander programma voor nodig
- Werkt met alle software die P1-gegevens kan lezen: Home Assistant (DSMR Smart Meter),
  Domoticz (P1 Smart Meter with LAN interface), DSMR-reader of een script dat je zelf
  schrijft. Je vindt Piepr op `piepr.local`, poort `8088`, en er kunnen 5 programma's
  tegelijk meelezen
- Controleert elk bericht van je meter (een *telegram*) voordat hij het doorgeeft, zodat
  er geen beschadigde metingen in je software terechtkomen
- Wifi stel je in op je telefoon: je kiest je netwerk uit een lijst en vult het
  wachtwoord in
- Lukt het verbinden met je wifi niet, dan zet Piepr vanzelf zijn instelnetwerk weer aan
  en lees je daar wat er misging
- Kost ongeveer €5 aan onderdelen: een ESP32-C3 SuperMini (of een XIAO ESP32-S3), een
  RJ12-kabel, een weerstand en twee diodes
- Je soldeert de draden zelf, of je gebruikt de kleine [printplaat](hardware/pcb) die je
  kunt laten maken

<p align="center">
  <img src="assets/setup-flow.nl.png" alt="Wifi instellen op je telefoon: je kiest je netwerk, vult het wachtwoord in en slaat het op" width="820">
</p>

## Piepr gebruiken

1. Steek Piepr in de **P1-poort** van je meter en sluit hem aan op een USB-lader.
2. Wacht tot het lampje **dubbel knippert** en verbind je telefoon dan met het
   wifi-netwerk **Piepr-Setup**. Het wachtwoord is **piepr1234** (of je eigen
   `setup_pass`, als je de firmware zelf hebt gebouwd). De instelpagina opent vanzelf.
   Gebeurt dat niet, ga dan in je browser naar `http://192.168.4.1` terwijl je telefoon
   nog met Piepr-Setup verbonden is.
3. Kies je eigen wifi-netwerk, vul het wachtwoord in en sla het op. Let op: Piepr werkt
   alleen met wifi op **2,4 GHz**.
4. **Blijft het lampje branden**, dan is Piepr verbonden. Open `http://piepr.local` in
   je browser om te zien wat je meter doorgeeft.
5. Wil je de metingen ook in andere software gebruiken? Vul daar `piepr.local` in, met
   poort `8088`. In Home Assistant ga je naar Instellingen → Apparaten & diensten →
   Integratie toevoegen → DSMR Smart Meter → Netwerk. Kies als DSMR-versie 4 of 5 (die
   staat meestal op de voorkant van je meter); in België is dat 5B.

Wil je Piepr later met een ander wifi-netwerk verbinden? Houd dan de **BOOT**-knop
ongeveer 5 seconden ingedrukt, tot het lampje dubbel knippert.

<p align="center">
  <img src="assets/status-page.nl.png" alt="De statuspagina van Piepr op een computer en op een telefoon: op dit moment 412 W verbruik, het verbruik van vandaag, deze week en deze maand met een staafje per kwartier van vandaag, de meterstanden en het aantal telegrammen dat is binnengekomen" width="820">
</p>

| Lampje | Wat het betekent |
|---|---|
| brandt, met een korte flikkering bij elke meting | Piepr is verbonden en leest je meter uit |
| knippert gelijkmatig | Piepr zoekt je wifi |
| knippert twee keer kort, dan een pauze | instelmodus: verbind je telefoon met Piepr-Setup |

| Probleem | Wat je kunt doen |
|---|---|
| Piepr-Setup staat niet tussen je wifi-netwerken | Wacht 5 minuten, of houd BOOT ingedrukt tot het lampje dubbel knippert |
| Je eigen netwerk staat niet in de lijst | Piepr ziet alleen netwerken op 2,4 GHz met een goed signaal. Zet je router of een wifi-versterker dichter bij de meter, of kies *Ander netwerk…* en typ de naam zelf in |
| `piepr.local` doet het niet | Zoek `piepr` op in de lijst met apparaten van je router en gebruik het IP-adres dat erbij staat |

## Meters

| Meter | P1-versie | |
|---|---|---|
| Nederlandse slimme meters | DSMR 4.x, 5.x | werkt |
| Belgische digitale meters (Fluvius) | e-MUCS P1 | werkt; zet eerst de gebruikerspoorten aan op [mijn.fluvius.be/poortbeheer](https://mijn.fluvius.be/poortbeheer) |

Piepr is ontwikkeld op een Landis+Gyr E350 (DSMR 4.0). Werkt er iets niet met jouw
meter? Laat het weten met een
[metermelding](https://github.com/ViezeVingertjes/piepr/issues/new?template=meter-report.yml).

## Zelf bouwen

1. De hardware: in de [bouwgids](hardware/README.nl.md) lees je welke onderdelen je nodig
   hebt, hoe je ze aansluit en hoe je onderweg controleert of alles klopt.
2. De firmware (de software die op Piepr draait):
   [installeer die vanuit je browser](https://piepr.nl/installeren/), of bouw hem zelf
   met de [firmwaregids](firmware/README.md) (in het Engels).

| Map | Wat erin zit |
|---|---|
| [`hardware/`](hardware) | De bouwgids, de aansluitschema's en de [printplaat](hardware/pcb) |
| [`firmware/`](firmware) | De firmware (ESP-IDF), met tests en fuzzers |
| [`assets/`](assets) | Het logo en de afbeeldingen |
| [`tools/`](tools) | Een [nepmeter](tools/p1sim) om mee te testen (in het Engels) en het script dat de afbeeldingen maakt |

## Licentie

MIT, zie [LICENSE](LICENSE). Voor de printplaat in [`hardware/pcb`](hardware/pcb) geldt de
CERN Open Hardware Licence v2, Permissive.
