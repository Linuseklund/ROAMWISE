# Frame Player

Spelar dina TouchDesigner-filmer (16:9) i loop på Samsung The Frame.

```
 Datorn                                   Samsung The Frame
 ┌───────────────────────────┐   Wi-Fi    ┌───────────────────────────┐
 │ server/  (Node, port 8080)│ ◄────────► │ tv/  (Tizen-app)          │
 │  • uppladdningssida       │            │  • spelar spellistan i    │
 │  • lagrar filmerna        │            │    loop, helskärm 16:9    │
 │  • konverterar .mov → MP4 │            │  • tonar via svart        │
 └───────────────────────────┘            └───────────────────────────┘
```

- **Ladda upp** genom att dra in filmer på en webbsida. Ändra ordning, pausa och döp om klipp där.
- **TV:n hämtar ändringar själv** inom 15 sekunder. Du behöver aldrig röra TV:n efter installationen.
- **En film** loopar utan glapp. **Flera filmer** spelas i tur och ordning (eller blandat) och tonar via svart mellan klippen.
- **ProRes eller HAP från TouchDesigner?** Om datorn har [ffmpeg](https://ffmpeg.org) konverteras `.mov`, `.mkv`, `.avi` och `.mxf` automatiskt till H.264 i 1920×1080. Är bilden inte 16:9 får den svarta kanter.

## 1. Starta servern på datorn

Kräver [Node.js](https://nodejs.org) 18 eller senare. Inga paket behöver installeras.

```bash
cd frame-player
npm start
```

Servern skriver ut två adresser:

```
  Ladda upp filmer:  http://localhost:8080
  Adress för TV:n:   http://192.168.1.20:8080
```

Öppna den första i webbläsaren och dra in dina filmer. Den andra skriver du in på TV:n.
Filmerna sparas i `server/data/videos/`.

> Datorn måste vara igång och på samma nätverk som TV:n när filmerna ska spelas, eftersom TV:n strömmar filmerna från den.
> En Raspberry Pi eller en NAS med Node fungerar också bra som server.

## 2. Installera appen på TV:n

Samsung släpper inte in egna appar i sin App Store utan granskning. Därför installerar man den själv i utvecklarläge. Det görs en gång.

**a) Slå på utvecklarläge på TV:n**
1. Öppna **Appar** på TV:n.
2. Tryck **1 2 3 4 5** på fjärrkontrollen. På Frames solar remote: använd sifferknappen på skärmen.
3. Slå på **Developer mode** och ange datorns IP-adress (den i adressen ovan, utan `:8080`).
4. Starta om TV:n: håll in strömknappen tills den startar om.

**b) Installera Tizen Studio på datorn**
1. Ladda ner [Tizen Studio](https://developer.tizen.org/development/tizen-studio/download).
2. Lägg till följande i **Package Manager → Extension SDK**: *TV Extensions* och *Samsung Certificate Extension*.
3. Öppna **Certificate Manager**. Skapa ett **Samsung**-certifikat (inte Tizen) med typen **TV** och logga in med ditt Samsung-konto. Välj att lägga till TV:ns DUID när du blir tillfrågad, det hämtas automatiskt när TV:n är ansluten i nästa steg.

**c) Anslut och installera**
1. Öppna **Device Manager** → **Remote Device Manager** → **+**. Ange TV:ns IP-adress och port `26101`, och slå på anslutningen.
2. Skapa paketet och installera det på TV:n, antingen från terminalen:

   ```bash
   cd frame-player/tv
   tizen package -t wgt -s <namnet-på-ditt-certifikat>
   tizen install -n "Frame Player.wgt" -t <TV:ns-namn-i-device-manager>
   ```

   …eller i Tizen Studio: **File → Import → Tizen → Tizen Project**, välj mappen `tv/`, högerklicka på projektet och välj **Run As → Tizen Web Application**.

**d) Första start**
Appen **Frame Player** finns nu under Appar. Första gången frågar den efter serveradressen, till exempel `http://192.168.1.20:8080`. Du kan skriva bara `192.168.1.20`, så läggs `http://` och `:8080` till automatiskt. Adressen sparas.

### Utan Tizen Studio (snabbtest)

Öppna TV:ns webbläsare **Internet** och gå till `http://<datorns-ip>:8080/player/`. Det fungerar för att testa, men webbläsaren kan stängas av TV:ns skärmsläckare och visar sitt adressfält. Appen är det stabila alternativet.

## Fjärrkontrollen

| Knapp | Funktion |
|---|---|
| ◀ / ▶ (eller kanal −/+) | Föregående / nästa film |
| OK / Play/Paus | Pausa / spela |
| ▼ / Info | Visa vilken film som spelas och serveradressen |
| ▲ | Byt serveradress |
| Tillbaka | Avsluta appen |

## Export från TouchDesigner

Använd **Movie File Out TOP**:

- **Type:** Movie
- **Movie Codec:** H.264 (eller H.265/HEVC för 4K med mindre filer)
- **Upplösning:** 1920×1080 eller 3840×2160 (16:9)
- **Frame rate:** 30 eller 60 fps
- **Fil:** `.mp4`

Gör sista bildrutan sömlös mot den första, så blir loopen osynlig. **HAP** och **ProRes** kan TV:n inte spela upp. Antingen exporterar du H.264 direkt, eller så låter du servern konvertera filen. Det sista kräver ffmpeg.

## Tips för The Frame

- Art Mode kan bara visa stillbilder. Videon spelas därför i vanligt TV-läge, med appen öppen.
- Under **Inställningar → Allmänt → Eco-läge / Energibesparing**: stäng av **Automatisk avstängning** och **Stäng av vid ingen signal**, annars kan TV:n stänga av sig efter en stund.
- Rörelsesensorn och nattläget för Art Mode påverkar inte appen.
- Om TV:n har varit i Art Mode eller standby återupptar appen uppspelningen när du går tillbaka till den.

## Filer

```
frame-player/
├── package.json        npm start
├── server/
│   ├── server.js       server utan beroenden (uppladdning, spellista, strömning med Range-stöd)
│   ├── public/         uppladdningssidan
│   └── data/           filmer + playlist.json (skapas automatiskt, finns inte i git)
└── tv/                 Tizen-appen (serveras också på /player/)
    ├── config.xml
    ├── index.html, player.js, style.css
    └── icon.png
```
