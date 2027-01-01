# Dimma

En synt för dub-ackord, som VST3 (Mac, Windows, Linux) och AU (Mac). Skriv en ton i
MIDI-klippet, så bygger Dimma ackordet och spelar det i ett rytmiskt mönster genom filter,
distorsion, phaser, bandeko och reverb.

Mappen är fristående från resten av repot.

Idén och upplägget kommer från [DUBZY SYNTH](https://github.com/xguidosantiago/Dubzy): en
ackordsynt med stegmönster och samma sorts effekter i kedjan. Koden, presetsen och utseendet är
gjorda från grunden, utan att titta i dess källkod.

Den ser ut som ett mätinstrument från 70-talet: borstad plåt, bakelitrattar, mekaniska tangenter,
katodstrålerör och VU-mätare. På telefonen känns rattarnas lägen i fingret.

## Så funkar den

| Del | Vad den gör |
| --- | --- |
| **Rhythm** | 64 mönster och ett eget, på 16 eller 32 steg. Klicka på stegen för accent, normal, svag eller av. *Pattern* spelar mönstret medan du håller en tangent, *MIDI* slår ackordet en gång per tryck. *Swing* försenar vartannat steg. *Humanize* låter stegen komma lite sent och olika hårt, som från en hand, men likadant varje gång låten spelas. |
| **Chord** | 13 ackordtyper. *Thru* spelar de toner du håller ned, som de är. |
| **Oscillators** | Två oscillatorer med åtta vågformer, FM, detune och sub. |
| **Filter** | 24 dB lågpass, bandpass eller högpass, med envelope per slag och långsam LFO. |
| **Distortion** | Tape, Tube, Fuzz, Crush. |
| **Phaser, Delay, Reverb** | Ekot följer låtens tempo. Över 100 % feedback matar det sig självt. |
| **Output** | *Low cut* lämnar plats för kick och bas. *Width* går från mono till extra brett. *Dust* är knaster och brus. |

- Tärningen slumpar en modul. *Randomise all* slumpar mönster, swing, humanize, gate, accent, ackord, ljud och
  effekter, men rör inte Rate, Chance, MIDI-läget, Dust, Low cut, Width eller volymen.
- *Undo* och *Redo* går ett steg i taget, hundra steg bakåt.
- *Panic* tystar allt direkt, även ekot.
- Håll Shift för att vrida fint. Dubbelklicka på en ratt för att nollställa den. Klicka på värdet för
  att skriva in ett nytt. Raden längst ned förklarar det du pekar på.
- Klicka mellan reglagen och tryck Tabb för att styra med tangentbordet: pilarna ändrar, Enter öppnar.
- Egna presets sparas i `Dokument/Dimma Presets`.
- Utan värdtempo ställer du tempot genom att dra i BPM-siffran.

Installation: se [INSTALLERA.txt](INSTALLERA.txt).

## Som eget program, med Launch Control XL 3

`Dimma.app` är samma synt utan musikprogram. Koppla in en Novation Launch Control XL 3 med USB och
öppna programmet, så tar det över rattar, lampor och skärm. Knappen *Controller* i fönstret visar vad
varje reglage gör just nu.

| På kontrollern | Gör |
| --- | --- |
| 24 rattar | Sida 1: oscillatorer, filter, ackordets attack och decay, distorsion, phaser. Sida 2: rytm, ackord, reverb, delay, output |
| 8 reglage | Cutoff, Envelope, Decay, Drive, Delay feedback, Delay mix, Reverb mix, Volume. Ett reglage som står fel tar över först när det passerar ljudets värde |
| 16 knappar | Toner i vald skala, övre raden en oktav upp |
| Solo/Arm | Byter mellan skala och piano. Med Shift: Pattern eller MIDI |
| Mute/Select | Gör knapparna till rytmens steg. Med 32 steg visar ett tryck till steg 17 till 32 |
| Shift + Mute/Select | 16 eller 32 steg |
| Play | *Hold*: tonen ligger kvar. Med Shift: tystar allt |
| Track | Förra och nästa ljud. Med Shift: ångra och gör om |
| Page | Rattsida. Med Shift: oktav |
| Record | Spelar in till `Musik/Dimma`. Med Shift: *Randomise all* |
| Novation-märket | Tappa tempot |
| Shift + knapp 1 till 12, 13 till 16 | Grundton, och moll, dorisk, dur eller mollpentatonisk |

Andra MIDI-klaviaturer och datorns tangenter fungerar också: A till L är toner, Z och X byter oktav,
mellanslag är *Hold*. Bara ett program i taget kan styras från kontrollern, så stäng Dimma innan du
använder den i ett annat. `Dimma --check` skriver ut om kontrollern svarar.

## I mobilen

`Mobile/` är samma synt för telefonen: samma ljudmotor och presets, med en skärm gjord för fingrar.
Den finns som webbsida och som iPhone-app.

- Tryck på en tangent, så spelar ackordet. Med *Hold* på fortsätter det tills du trycker igen.
- Dra upp och ned på en ratt. Dubbeltryck nollställer den. Tryck på en ratt med pil för en lista.
- Tryck på ett steg för accent, normal, svag eller av, eller dra över flera.
- *Tap* ställer tempot efter dina tryck. *Stop* tystar allt.

`Mobile/build.sh <JUCE> <mapp>` bygger webbsidan (kräver Emscripten), och
`Mobile/iphone.sh <JUCE> <mapp>` plockar ihop ett färdigt Xcode-projekt.
`node Mobile/icon.cjs` ritar om ikonerna till hemskärmen och Macen.
`DimmaTests phone <svar>` och `node Mobile/check.cjs <mapp> <svar>` jämför sidan med pluginen.
Ändras parametrar, mönster eller presets ska `data.js` från `DimmaTests phone` kopieras till `Mobile/web/`.

## Bygga

GitHub Actions bygger Mac och Windows vid varje ändring i mappen
([dimma.yml](../.github/workflows/dimma.yml)). Zip-filerna ligger under körningens *Artifacts*.

Lokalt behövs CMake och en C++20-kompilator:

```sh
cmake -S dimma -B dimma/build -DCMAKE_BUILD_TYPE=Release
cmake --build dimma/build --config Release --parallel
```

`DimmaTests` kör den riktiga pluginen mot en låtsasvärd och mäter ljudet: takt, tonhöjder,
slarvigt spelade byten, bypass, ekotider, nivåer, balans, vikning, sparade projekt, ångra och
slumpade extremlägen. `DimmaTests timing delay` kör bara de grupperna. `DimmaTests render <mapp>` skriver en
wav-fil per preset, och `DimmaTests shot <fil.png>` ritar gränssnittet.

| Fil | Innehåll |
| --- | --- |
| `Source/Dsp.h` | Oscillatorer, filter och effekter |
| `Source/Engine.*` | Klocka, ackordslag och signalkedja |
| `Source/Patterns.h`, `Chords.h`, `Presets.h` | Det musikaliska innehållet |
| `Source/Values.*`, `Params.*` | Alla parametrar (id:n får aldrig byta namn) |
| `Source/Dice.*` | Slumpade ljud och mönster |
| `Source/PluginProcessor.*` | Koppling till värden, ångra, presets |
| `Source/PluginEditor.*`, `Look.h` | Gränssnittet |
| `App/Surface.*` | Launch Control XL 3: knappar, lampor och skärm |
| `App/App.cpp` | Det egna programmet (Mac och Linux) |
| `Mobile/Core.*` | Motorn för telefonen |
| `Mobile/web/`, `Mobile/iphone/` | Skärmen, och appen runt den |

## Licenser

Copyright (C) 2026 linuseklund. Dimma är fri programvara under
[GNU Affero General Public License, version 3](LICENSE) (AGPL-3.0-only) och kommer utan garantier.
Licensen gäller den här mappen, inte resten av repot.

- Du får använda, ändra, sprida och sälja Dimma, men den som får den, eller använder den över nätet,
  ska också få källkoden under samma licens.
- Musik du gör med Dimma är din och berörs inte.
- Länken till källkoden finns i presetmenyn, i `Source/PluginEditor.cpp` och `Mobile/web/index.html`.
  Flyttar koden ska båda ändras.
- [JUCE](https://juce.com) används under AGPLv3, typsnitten Barlow och Jost under
  SIL Open Font License ([Barlow](Resources/Barlow-OFL.txt), [Jost](Resources/Jost-OFL.txt)).
