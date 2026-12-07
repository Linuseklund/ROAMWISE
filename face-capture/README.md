# Face Capture → TouchDesigner → Higgsfield

Filma din ansiktsmimik och dina huvudrörelser i webbläsaren, styr TouchDesigner live med dem
och använd tagningen som rörelsereferens i Higgsfield.

```
Webbkamera ──► Face Capture (webbläsare, MediaPipe)
                 │  52 blendshapes + huvud-yaw/pitch/roll/xyz
                 ├─ live (WebSocket) ─► server.mjs ─ OSC/UDP ─► TouchDesigner (OSC In CHOP)
                 └─ inspelning ─► video.mp4  +  data.csv/json
                                     │               │
                                     │               └─► TouchDesigner (spela upp, rendera)
                                     └──────────────────► Higgsfield Motion Control
```

## Kom igång

Kräver Node.js 18 eller senare och Chrome eller Edge. Inga npm-paket behövs.

```bash
cd face-capture
node server.mjs                 # http://localhost:8787, OSC till 127.0.0.1:7000
# valfritt: node server.mjs --osc-host 192.168.1.20 --osc-port 7000 --port 8787
```

1. Öppna **http://localhost:8787** och klicka på **Starta kamera**. Godkänn kameraåtkomsten.
   Första gången laddas ansiktsmodellen från internet (cirka 4 MB).
2. Titta rakt in i kameran med ett avslappnat ansikte och klicka på **Kalibrera neutral**.
   Då blir dina värden i viloläge 0.
3. Klicka på **Anslut** för att skicka värdena live till TouchDesigner.
4. Klicka på **● Spela in**. Varje tagning ger tre filer:
   - **Video** (MP4, eller WebM i vissa webbläsare): ospeglad och utan överlägg. Det här är den
     du använder i Higgsfield.
   - **CSV**: en rad per bildruta med fast bildfrekvens (24/30/60), samma kanaler som live.
   - **JSON**: samma data plus metadata.

Tips för en bra tagning: jämnt ljus framifrån, ansiktet fyller ungefär en tredjedel av bilden,
lugn bakgrund och inga starka motljus. Överdriv mimiken lite, eftersom AI-överföring brukar
dämpa den.

## Kanaler

| Kanal | Enhet | Beskrivning |
|---|---|---|
| `head_yaw`, `head_pitch`, `head_roll` | grader | huvudets rotation |
| `head_tx`, `head_ty`, `head_tz` | cm | huvudets position i förhållande till kameran |
| `browDownLeft` … `noseSneerRight` (52 st) | 0–1 | ARKit-kompatibla blendshapes (`jawOpen`, `eyeBlinkLeft`, `mouthSmileRight` …) |
| `face_found` | 0/1 | 0 när ansiktet tappas. Då ligger senaste värdena kvar. |

Kanalnamnen är desamma live via OSC (adress `/jawOpen` osv.) och i CSV-filen. Därför fungerar
samma TouchDesigner-nätverk med både live- och inspelad data.

## TouchDesigner

### Live via OSC (rekommenderas)
1. Lägg till en **OSC In CHOP**: *Network Port* `7000`. Kanalerna dyker upp när du är ansluten
   och ett ansikte syns.
2. Om kanalnamnen får ett inledande `/` kan du ta bort det med en **Rename CHOP**
   (*From* `/*` → *To* `*`).
3. Bygg vidare, till exempel så här:
   - **Select CHOP** (`jawOpen eyeBlink* mouthSmile*`) → **Lag/Filter CHOP** för mjukare rörelse.
   - Exportera `head_yaw/pitch/roll` till en Geometry COMP:s `ry/rx/rz` med negativt tecken där
     det behövs, eller referera direkt: `op('oscin1')['head_yaw']`.
   - Styr blendshapes på en importerad FBX-figur. ARKit-namnen matchar de flesta
     ARKit-riggade huvuden (Ready Player Me, MetaHuman-exporter, Character Creator).
   - Eller använd värdena till grafik: partiklar, displacement, färg, ljud.

### Direkt utan Node (Web Server DAT)
Använd [`touchdesigner/webserver_callbacks.py`](touchdesigner/webserver_callbacks.py), med
instruktionerna överst i filen. Ändra adressen i appen till `ws://localhost:9980` och öppna
`index.html` direkt i Chrome.

### Inspelad tagning
1. **File In DAT** → välj tagningens `.csv`.
2. **DAT to CHOP**: *Output* = `Channel per Column`, *First Row is* = `Names`,
   *First Column is* = `Values`. Sätt *Sample Rate* till samma fps som du exporterade med.
3. Ta bort `frame`/`time` med en **Delete CHOP**. CHOP:en innehåller nu hela tagningen som
   samples. Spela upp den med timelinen (sätt projektets fps till samma värde som exporten), så
   ger `op('delete1')['jawOpen'].eval()` värdet för aktuell bildruta. Du kan också använda en
   **Lookup CHOP** som styrs av en Timer CHOP.
4. Lägg tagningens video i en **Movie File In TOP** med samma fps. Då ligger data och bild i fas.

### Rendera för Higgsfield
Rendera resultatet, till exempel en stiliserad avatar eller ett ansikte som styrs av datan, med
**Movie File Out TOP**: *Type* `Movie`, *Video Codec* `H.264`, 1080p, 24 eller 30 fps.

## Higgsfield

Motion Control i Higgsfield tar en **referensvideo med rörelse** och en **bild på karaktären**.
Rörelsen och mimiken förs sedan över till karaktären.

1. Välj vilken video du ska använda:
   - **Rå tagning** (`face_takeXX.mp4`): ger mest exakt mimik. Oftast bäst.
   - **TouchDesigner-rendering**: när du vill att Higgsfield ska följa en stiliserad version,
     eller när du har kombinerat eller klippt flera tagningar.
2. I Higgsfield väljer du **Motion Control**, laddar upp videon som rörelsereferens och
   karaktärsbilden som referensbild. Välj samma bildformat som tagningen (16:9 eller 9:16).
3. Håll klippen korta, ungefär 3–10 sekunder, och ha ansiktet stort i bild. Ju tydligare mimik
   i referensen, desto bättre överföring.

Om webbläsaren spelade in WebM och Higgsfield inte tar emot filen kan du konvertera den:

```bash
ffmpeg -i face_take01.webm -c:v libx264 -pix_fmt yuv420p -r 30 -c:a aac face_take01.mp4
```
