# Muller

Bassynt i webbläsaren, för djupa subbasar, Reese och deep house. Ren HTML, CSS och JavaScript utan byggsteg.

## Spela

- **Plattorna** ligger alltid i tonarten. Dra uppåt för mer ljus, glid i sidled för att glida mellan toner.
- **Konen** är filtret. Höger blir ljusare, upp vassare. Ringarna i konen är ljudets vågform.
- **Starta** sätter igång beat och basmönster. Då flyttar plattorna mönstret till en ny grundton.
- **Spela in** skriver det du spelar rakt in i mönstret. Långa toner binds ihop.
- **Överraska mig** skakar om ljudet men låter djup och volym vara.

| Tangent | Gör |
| --- | --- |
| A till L, Q till O | Nedre och övre raden |
| Z, X | Oktav |
| Mellanslag | Starta och stoppa |
| Vänster, höger | Föregående och nästa ljud |
| Skift medan du drar i en ratt | Finjustera |
| Dubbelklick på en ratt | Tillbaka till ljudets värde |

Under **Mer** finns länk till ljudet, export av fyra takter bas som WAV (24 bitar, utan trummor och pump, går runt utan skarv)
och MIDI. MIDI kräver en webbläsare med stöd, till exempel Chrome. Egna ljud sparas i webbläsaren.

## Ljudbank

37 ljud: Djup sub, Reese, Varm analog, Orgel, FM, Rullande, Dub och Syra.

## Filer

| Fil | Innehåll |
| --- | --- |
| `engine.js` | Ljudmotorn: oscillatorer, stegfilter, kurvor, LFO, smuts, kompressor, bredd, rum, trummor och sekvens |
| `worklet.js` | Kör motorn i webbläsarens ljudtråd |
| `sounds.js` | Parametrar, skalor, mönster och ljudbank |
| `app.js`, `style.css` | Panelen |

## Prov

    npm test            # motorn
    npm run test:app    # hela sidan i Chromium, kräver Playwright
    npm run levels      # mäter om nivåerna efter ändringar i ljudbanken

Typsnitten Bagel Fat One och Rubik har SIL Open Font License, se `fonts`.
