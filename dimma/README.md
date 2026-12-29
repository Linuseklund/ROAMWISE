# Dimma

En synt för dub-ackord, som VST3 (Mac, Windows, Linux) och AU (Mac). Skriv en ton i
MIDI-klippet, så bygger Dimma ackordet och spelar det i ett rytmiskt mönster genom filter,
distorsion, phaser, bandeko och reverb.

Mappen är fristående från resten av repot.

Idén kommer från [DUBZY SYNTH](https://github.com/xguidosantiago/Dubzy). Koden, mönstren,
presetsen och utseendet är egna, och inget är hämtat därifrån.

## Så funkar den

| Del | Vad den gör |
| --- | --- |
| **Rhythm** | 64 mönster och ett eget. Klicka på stegen för accent, normal, svag eller av. *Pattern* spelar mönstret, *MIDI* följer dina egna toner. |
| **Chord** | 13 ackordtyper. *Thru* spelar de toner du håller ned, som de är. |
| **Oscillators** | Två oscillatorer med åtta vågformer, FM, detune och sub. |
| **Filter** | 24 dB lågpass, bandpass eller högpass, med envelope per slag och långsam LFO. |
| **Distortion** | Tape, Tube, Fuzz, Crush. |
| **Phaser, Delay, Reverb** | Ekot följer låtens tempo. Över 100 % feedback matar det sig självt. |
| **Output** | *Dust* är knaster och brus. |

- Tärningen slumpar en modul, *Randomise all* slumpar allt utom volymen. *Undo* tar tillbaka det.
- Dubbelklicka på en ratt för att nollställa den. Klicka på ett värde med pil för att få en lista.
- Egna presets sparas i `Dokument/Dimma Presets`.
- Utan värdtempo ställer du tempot genom att dra i BPM-siffran.

Installation: se [INSTALLERA.txt](INSTALLERA.txt).

## Bygga

GitHub Actions bygger Mac och Windows vid varje ändring i mappen
([dimma.yml](../.github/workflows/dimma.yml)). Zip-filerna ligger under körningens *Artifacts*.

Lokalt behövs CMake och en C++20-kompilator:

```sh
cmake -S dimma -B dimma/build -DCMAKE_BUILD_TYPE=Release
cmake --build dimma/build --config Release --parallel
```

`DimmaTests` kör den riktiga pluginen mot en låtsasvärd och mäter ljudet: takt, tonhöjder,
ekotider, nivåer, sparade projekt och slumpade extremlägen. `DimmaTests render <mapp>` skriver en
wav-fil per preset, och `DimmaTests shot <fil.png>` ritar gränssnittet.

| Fil | Innehåll |
| --- | --- |
| `Source/Dsp.h` | Oscillatorer, filter och effekter |
| `Source/Engine.*` | Klocka, ackordslag och signalkedja |
| `Source/Patterns.h`, `Chords.h`, `Presets.h` | Det musikaliska innehållet |
| `Source/Params.*` | Alla parametrar (id:n får aldrig byta namn) |
| `Source/PluginProcessor.*` | Koppling till värden, slump, ångra, presets |
| `Source/PluginEditor.*`, `Look.h` | Gränssnittet |

## Licenser

JUCE används antingen under AGPLv3 eller JUCE:s egen licens. Välj en av dem innan du sprider
pluginen vidare. Typsnittet Barlow har SIL Open Font License.
