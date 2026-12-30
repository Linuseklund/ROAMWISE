// Parametrar och ljudbank. Värdena är i riktiga enheter: Hz, sekunder, cent, dB.

export const LFO_NAMES = ['2 takter', '1 takt', '1/2', '1/4.', '1/4', '1/4T', '1/8', '1/8T', '1/16', '1/16T'];
const pct = v => Math.round(v * 100) + ' %';
const sec = v => v < 1 ? Math.round(v * 1000) + ' ms' : v.toFixed(1).replace('.', ',') + ' s';
const WAVES = ['Sinus', 'Triangel', 'Såg', 'Fyrkant'];
const wave = v => { const i = Math.floor(v), f = v - i; return f < 0.08 ? WAVES[i] : f > 0.92 ? WAVES[i + 1] : WAVES[i] + ' +' + Math.round(f * 100); };
const semi = v => ({ '-12': 'Oktav ned', 0: 'Samma', 7: 'Kvint', 12: 'Oktav', 19: 'Okt + kvint', 24: '2 oktaver' }[v] || (v > 0 ? '+' : '') + v + ' st');

// id: [namn, min, max, grundvärde, kurva, visning]
export const PARAMS = {
  w1: ['Våg 1', 0, 3, 2, 'lin', wave],
  uni: ['Tjocklek', 0, 1, 0, 'lin', pct],
  w2: ['Våg 2', 0, 3, 2, 'lin', wave],
  int: ['Intervall', -12, 24, 0, 'int', semi],
  det: ['Sväv', 0, 50, 6, 'lin', v => v.toFixed(0) + ' cent'],
  mix2: ['Blandning', 0, 1, 0, 'lin', pct],
  fm: ['FM', 0, 1, 0, 'lin', pct],
  sub: ['Djup', 0, 1, 0.5, 'lin', pct],
  cut: ['Ljus', 40, 10000, 500, 'exp', v => v < 1000 ? Math.round(v) + ' Hz' : (v / 1000).toFixed(1).replace('.', ',') + ' kHz'],
  res: ['Resonans', 0, 1, 0.1, 'lin', pct],
  famt: ['Svep', -1, 1, 0.2, 'lin', v => (v > 0 ? '+' : '') + pct(v)],
  fdec: ['Sveptid', 0.02, 3, 0.3, 'exp', sec],
  fdrv: ['Värme', 0, 1, 0.3, 'lin', pct],
  key: ['Följ tonen', 0, 1, 0.4, 'lin', pct],
  a: ['Attack', 0.001, 1, 0.003, 'exp', sec],
  d: ['Decay', 0.03, 4, 0.5, 'exp', sec],
  s: ['Sustain', 0, 1, 0.8, 'lin', pct],
  r: ['Release', 0.01, 3, 0.09, 'exp', sec],
  glide: ['Glid', 0, 0.5, 0.05, 'lin', sec],
  punch: ['Anslag', 0, 1, 0, 'lin', pct],
  ldep: ['Rörelse', 0, 1, 0, 'lin', pct],
  dist: ['Smuts', 0, 1, 0, 'lin', pct],
  comp: ['Tryck', 0, 1, 0.3, 'lin', pct],
  wid: ['Bredd', 0, 1, 0, 'lin', pct],
  room: ['Rum', 0, 1, 0, 'lin', pct],
  vol: ['Volym', -24, 9, 0, 'lin', v => (v > 0 ? '+' : '') + v.toFixed(1).replace('.', ',') + ' dB']
};
// Val: [namn, alternativ, grundvärde]
export const CHOICES = {
  sub8: ['Djupets oktav', ['Samma', 'En ned'], 1],
  ftype: ['Filtertyp', ['Mjukt', 'Djupt', 'Band'], 1],
  lrate: ['Takt', LFO_NAMES, 4],
  lshape: ['Form', ['Våg', 'Fall', 'Hack', 'Slump'], 0],
  ltgt: ['Styr', ['Ljus', 'FM', 'Volym'], 0],
  dtype: ['Sorts smuts', ['Rör', 'Fuzz', 'Vikt'], 0]
};
export const DEFAULTS = {};
for (const k in PARAMS) DEFAULTS[k] = PARAMS[k][3];
for (const k in CHOICES) DEFAULTS[k] = CHOICES[k][2];

export const SCALES = { moll: ['Moll', [0, 2, 3, 5, 7, 8, 10]], dorisk: ['Dorisk', [0, 2, 3, 5, 7, 9, 10]], penta: ['Mollpenta', [0, 3, 5, 7, 10]], dur: ['Dur', [0, 2, 4, 5, 7, 9, 11]], krom: ['Alla toner', [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11]] };
export const KEYS = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'H'];

// Mönster i 16 steg. Tal är halvtoner från grundtonen, . paus, - håll kvar, ! hård, ~ glid till nästa
const PAT = {
  vila: '0 - - - . . . 0 - - . . 3 - - .', baktakt: '. . 0 - . . 0 - . . 0 - . . 3 -', lang: '0 - - - - - - - -4 - - - -2 - - -', puls: '0 . . 0 . . 0 - . . 0 . 3 . -2 .',
  tag: '0 - - - - - - . 0 - - 3 - - - -', fall: '0 - - - -4 - - - -5 - - - -2 - - -', stop: '0 - - . . . 0 . . 3 - - - . -2 -',
  soffa: '. . 0 . . 0 . . 0 . . 3 . . -2 .', hopp: '0 . . 0 . . 12 . 0 . . 10 . 7 . .', kliv: '0 - . 0 . . 3 . 5 - . 3 . 0 . -2',
  orgel: '0 . . 0 . . 0 . . 0 . . 3 . 5 .', kyrka: '. . 0 . . . 0 . 3 . . 5 . . 7 .', klubb: '0 . 0 . . 7 . . 0 . 0 . . 10 . 7',
  glas: '0 . . 12 . . 0 . 10 . . 7 . . 3 .', dubbel: '. . 0 0 . . 0 . . . 0 0 . 3 . 5',
  rull: '. 0 0 0! . 0 0 0! . 0 0 0! . 0 3 0', vals: '. . 0 . 0 . 0! 0 . . 0 . 0 . 3! 5', motor: '0 . 0 0 . 0! . 0 0 . 0 0 . 3! . -2',
  dub: '0 - . . . . . . 0 - . 3 - . . .', eko: '. . . 0 - . . . . . 0 - . -2 - .',
  syra: '0! 0 12 . 0~ 3 0 . 0! . 10~ 12 0 . 3 -2', orm: '0~ 12 0 . 0 0! . 3~ 0 . 0~ 10 12! . 0 5'
};
export function readPattern(name) {
  const out = [];
  for (const t of PAT[name].split(' ')) {
    if (t === '.') out.push({ on: 0, n: 0, a: 0, s: 0 });
    else if (t === '-') { const q = out[out.length - 1]; q.s = 1; out.push({ on: 1, n: q.n, a: 0, s: 0 }); }
    else out.push({ on: 1, n: parseInt(t), a: t.includes('!') ? 1 : 0, s: t.includes('~') ? 1 : 0 });
  }
  return out;
}

// Varje sektion har sin egen färg, som ett skivomslag. Ljud: [namn, beskrivning, mönster, avvikelser från grundvärdena]
export const BANK = [
  { id: 'sub', name: 'Djup sub', color: '#5aa5e0', about: 'Under allt annat. Använd hörlurar eller riktiga högtalare.', sounds: [
    ['Havsgrav', 'Ren och mjuk, nästan bara tryck', 'vila', { w1: 0.4, sub: 0.95, cut: 170, res: 0, famt: 0.05, a: 0.008, s: 0.95, r: 0.13, dist: 0.12, comp: 0.35 }],
    ['Kolkällare', 'Dov såg med stor botten', 'puls', { w1: 2, sub: 0.9, cut: 125, res: 0.05, famt: 0.14, fdec: 0.25, s: 0.85, r: 0.1, fdrv: 0.45, dist: 0.1, comp: 0.4 }],
    ['Åskmoln', 'Lång 808 med duns', 'lang', { w1: 0, sub: 0.95, cut: 900, res: 0, famt: 0, punch: 0.6, d: 3, s: 0.15, r: 0.45, glide: 0.12, dist: 0.32, comp: 0.4 }],
    ['Gruvgång', 'Ihålig fyrkant långt ned', 'baktakt', { w1: 3, sub: 0.75, cut: 115, res: 0.12, famt: 0.1, s: 0.9, r: 0.08, fdrv: 0.55, dist: 0.18, comp: 0.4 }],
    ['Valsång', 'Glider långsamt mellan tonerna', 'fall', { w1: 0.8, sub: 0.85, cut: 210, res: 0.18, famt: 0.08, a: 0.02, s: 1, r: 0.3, glide: 0.28, ldep: 0.18, lrate: 1, room: 0.12, comp: 0.35 }],
    ['Tryckvåg', 'Kort och hård, lämnar plats åt kicken', 'soffa', { w1: 0, sub: 1, cut: 420, res: 0, punch: 0.3, d: 0.32, s: 0, r: 0.07, dist: 0.25, comp: 0.6 }]
  ] },
  { id: 'reese', name: 'Reese', color: '#f26a48', about: 'Två sågar som svävar mot varandra.', sounds: [
    ['Detroit', 'Den klassiska, mörk och rörlig', 'tag', { w1: 2, w2: 2, det: 17, mix2: 1, sub: 0.4, cut: 720, res: 0.12, famt: 0, fdrv: 0.45, s: 1, r: 0.12, dist: 0.22, comp: 0.5, wid: 0.35 }],
    ['Nattåg', 'Långsam svävning, dämpad', 'fall', { w1: 2, w2: 2, det: 8, mix2: 1, sub: 0.55, cut: 360, res: 0.15, famt: 0.04, fdrv: 0.5, s: 1, r: 0.15, ldep: 0.16, lrate: 0, dist: 0.18, comp: 0.5, wid: 0.3 }],
    ['Dimljus', 'Mjuk Reese för deep house', 'stop', { w1: 1.8, w2: 2, det: 11, mix2: 0.9, uni: 0.08, sub: 0.6, cut: 460, res: 0.08, famt: 0.08, fdec: 0.6, a: 0.025, s: 0.9, r: 0.2, fdrv: 0.3, comp: 0.4, wid: 0.45, room: 0.16 }],
    ['Tjära', 'Tjock, seg och smutsig', 'tag', { w1: 2.4, w2: 2.2, det: 13, mix2: 1, sub: 0.6, cut: 270, res: 0.22, famt: 0.1, fdec: 0.5, fdrv: 0.85, s: 1, r: 0.1, glide: 0.09, dist: 0.48, comp: 0.6, wid: 0.25 }],
    ['Getingbo', 'Bred och arg', 'stop', { w1: 2, w2: 2, det: 27, mix2: 0.9, uni: 0.6, sub: 0.5, cut: 1700, res: 0.15, famt: 0, fdrv: 0.5, s: 1, r: 0.1, dist: 0.5, dtype: 1, comp: 0.65, wid: 0.65 }],
    ['Slipsten', 'Filtret vandrar i takt', 'fall', { w1: 2, w2: 2.5, det: 15, mix2: 1, sub: 0.5, cut: 420, res: 0.4, famt: 0, fdrv: 0.55, s: 1, r: 0.12, ldep: 0.55, lrate: 2, dist: 0.3, comp: 0.55, wid: 0.4 }]
  ] },
  { id: 'analog', name: 'Varm analog', color: '#f5b933', about: 'Rund deep house, mjuk i kanterna.', sounds: [
    ['Sammet', 'Rund och varm, passar till allt', 'kliv', { w1: 2, w2: 3, det: 5, mix2: 0.6, sub: 0.55, cut: 300, res: 0.14, famt: 0.3, fdec: 0.35, fdrv: 0.4, a: 0.004, d: 0.6, s: 0.65, r: 0.1, dist: 0.12, comp: 0.35, wid: 0.12 }],
    ['Honung', 'Trög och söt', 'soffa', { w1: 1.4, w2: 1, det: 4, mix2: 0.5, sub: 0.6, cut: 380, res: 0.1, famt: 0.18, fdec: 0.5, fdrv: 0.35, a: 0.012, s: 0.8, r: 0.16, glide: 0.08, comp: 0.35, room: 0.08 }],
    ['Läderfåtölj', 'Tre tunga vågor, gammal modell', 'hopp', { w1: 2.6, w2: 2, int: 0, det: 9, mix2: 0.9, uni: 0.1, sub: 0.6, cut: 210, res: 0.25, famt: 0.38, fdec: 0.28, fdrv: 0.7, d: 0.5, s: 0.55, r: 0.09, dist: 0.15, comp: 0.4 }],
    ['Cigarrlåda', 'Kort och träig', 'klubb', { w1: 1.7, w2: 0, int: 12, mix2: 0.35, sub: 0.55, cut: 260, res: 0.2, famt: 0.42, fdec: 0.1, fdrv: 0.4, d: 0.28, s: 0.1, r: 0.07, punch: 0.12, comp: 0.4, room: 0.07 }],
    ['Eftermiddag', 'Bred och drömsk', 'stop', { w1: 2, w2: 3, det: 7, mix2: 0.5, uni: 0.22, sub: 0.55, cut: 520, res: 0.08, famt: 0.15, fdec: 0.7, a: 0.015, s: 0.85, r: 0.25, wid: 0.6, room: 0.2, comp: 0.35 }]
  ] },
  { id: 'orgel', name: 'Orgel', color: '#f4a0ba', about: 'Nittiotalets orgelbas från houseklubbarna.', sounds: [
    ['Kyrkkaffe', 'Klassisk houseorgel med klick', 'orgel', { w1: 0, w2: 0, int: 12, det: 0, mix2: 0.75, fm: 0.14, sub: 0.55, cut: 2600, res: 0, famt: 0.1, fdec: 0.08, punch: 0.22, d: 0.3, s: 0.6, r: 0.05, dist: 0.1, comp: 0.4 }],
    ['Dragspak', 'Med kvinten på', 'kyrka', { w1: 0, w2: 0, int: 19, det: 0, mix2: 0.5, fm: 0.1, sub: 0.6, cut: 3200, res: 0, famt: 0, punch: 0.18, d: 0.4, s: 0.7, r: 0.05, dist: 0.16, comp: 0.4, room: 0.08 }],
    ['Källarorgel', 'Dovare, mer kropp', 'klubb', { w1: 0.8, w2: 0, int: 12, det: 2, mix2: 0.6, fm: 0.1, sub: 0.75, cut: 620, res: 0.1, famt: 0.2, fdec: 0.1, punch: 0.15, d: 0.35, s: 0.55, r: 0.06, fdrv: 0.4, comp: 0.45 }],
    ['Knackis', 'Torr och perkussiv', 'orgel', { w1: 0, w2: 1, int: 24, det: 0, mix2: 0.45, fm: 0.24, sub: 0.6, cut: 1900, res: 0.1, famt: 0.25, fdec: 0.05, punch: 0.35, d: 0.16, s: 0.15, r: 0.05, dist: 0.12, comp: 0.5 }]
  ] },
  { id: 'fm', name: 'FM', color: '#86d3c6', about: 'Hårda, glasklara och studsiga.', sounds: [
    ['Lördagskväll', 'Den där basen från 1988', 'glas', { w1: 1.6, w2: 0, int: 0, det: 2, mix2: 0.2, fm: 0.42, sub: 0.5, cut: 1500, res: 0.1, famt: 0.2, fdec: 0.16, d: 0.4, s: 0.35, r: 0.06, punch: 0.1, dist: 0.1, comp: 0.45 }],
    ['Glasfiber', 'Ljus kant, snabb svans', 'dubbel', { w1: 0, w2: 0, int: 12, det: 3, mix2: 0, fm: 0.5, sub: 0.45, cut: 4500, res: 0, famt: 0, fdec: 0.14, d: 0.35, s: 0.25, r: 0.06, punch: 0.1, comp: 0.45, wid: 0.15 }],
    ['Gummisnodd', 'Elastisk och rolig', 'hopp', { w1: 0, w2: 0, int: 0, det: 0, mix2: 0, fm: 0.58, sub: 0.4, cut: 2200, res: 0.15, famt: 0.1, fdec: 0.24, d: 0.5, s: 0.3, r: 0.07, glide: 0.07, comp: 0.4 }],
    ['Klocktorn', 'Metall i anslaget, mjuk botten', 'kyrka', { w1: 0, w2: 0, int: 19, det: 4, mix2: 0.08, fm: 0.4, sub: 0.7, cut: 5200, res: 0, famt: 0, fdec: 0.3, d: 0.9, s: 0.3, r: 0.2, room: 0.2, wid: 0.2, comp: 0.35 }]
  ] },
  { id: 'rull', name: 'Rullande', color: '#f58f3c', about: 'Korta toner som driver golvet.', sounds: [
    ['Grusväg', 'Torr såg, rullar mellan kickarna', 'rull', { w1: 2, w2: 3, det: 6, mix2: 0.4, sub: 0.6, cut: 210, res: 0.25, famt: 0.36, fdec: 0.09, fdrv: 0.5, d: 0.2, s: 0.25, r: 0.05, dist: 0.2, comp: 0.5 }],
    ['Trampolin', 'Studsar med resonans', 'vals', { w1: 3, w2: 2, det: 4, mix2: 0.3, sub: 0.55, cut: 190, res: 0.5, famt: 0.45, fdec: 0.12, fdrv: 0.4, d: 0.25, s: 0.2, r: 0.05, punch: 0.1, dist: 0.12, comp: 0.5 }],
    ['Maskinrum', 'Mörk och mekanisk', 'motor', { w1: 2.5, w2: 1, int: 7, det: 3, mix2: 0.3, sub: 0.65, cut: 160, res: 0.3, famt: 0.3, fdec: 0.07, fdrv: 0.7, d: 0.18, s: 0.2, r: 0.04, dist: 0.38, comp: 0.6, room: 0.06 }],
    ['Kvack', 'Funkig och pratig', 'vals', { w1: 2.8, w2: 2, det: 5, mix2: 0.3, sub: 0.5, cut: 170, res: 0.62, famt: 0.56, fdec: 0.15, fdrv: 0.5, ftype: 1, d: 0.35, s: 0.35, r: 0.06, dist: 0.15, comp: 0.45 }]
  ] },
  { id: 'dub', name: 'Dub', color: '#b3a8ea', about: 'Rök, betong och mycket plats.', sounds: [
    ['Betong', 'Tung och stilla', 'dub', { w1: 1, sub: 0.9, cut: 190, res: 0.1, famt: 0.12, fdec: 0.3, fdrv: 0.4, a: 0.006, s: 0.9, r: 0.18, dist: 0.18, comp: 0.45, room: 0.1 }],
    ['Trapphus', 'Med eko av rummet', 'eko', { w1: 2, w2: 2, det: 8, mix2: 0.5, sub: 0.7, cut: 280, res: 0.3, famt: 0.3, fdec: 0.25, d: 0.5, s: 0.5, r: 0.2, room: 0.5, wid: 0.3, comp: 0.4 }],
    ['Rökridå', 'Andas långsamt', 'lang', { w1: 1.8, w2: 3, det: 9, mix2: 0.5, sub: 0.75, cut: 230, res: 0.25, famt: 0.05, a: 0.03, s: 0.95, r: 0.35, ldep: 0.4, lrate: 1, room: 0.25, wid: 0.35, comp: 0.4 }],
    ['Skankbas', 'Fyrkant med gung', 'dub', { w1: 2.9, sub: 0.75, cut: 260, res: 0.15, famt: 0.2, fdec: 0.18, fdrv: 0.35, d: 0.6, s: 0.6, r: 0.1, glide: 0.07, ldep: 0.2, lrate: 6, room: 0.14, comp: 0.4 }]
  ] },
  { id: 'syra', name: 'Syra', color: '#dbe04a', about: 'Skrikiga filter. Dra i konen medan den spelar.', sounds: [
    ['Gul gubbe', 'Klassisk syra som studsar', 'syra', { w1: 2, sub: 0.25, cut: 240, res: 0.86, famt: 0.5, fdec: 0.17, fdrv: 0.45, d: 0.6, s: 0.4, r: 0.05, glide: 0.06, dist: 0.25, comp: 0.4 }],
    ['Citron', 'Ihålig och sur', 'orm', { w1: 3, sub: 0.25, cut: 300, res: 0.8, famt: 0.44, fdec: 0.14, fdrv: 0.35, d: 0.5, s: 0.35, r: 0.05, glide: 0.06, dist: 0.12, comp: 0.4, room: 0.08 }],
    ['Batterisyra', 'Överstyrd och frätande', 'syra', { w1: 2.2, sub: 0.35, cut: 330, res: 0.82, famt: 0.5, fdec: 0.2, fdrv: 0.8, d: 0.7, s: 0.5, r: 0.06, glide: 0.07, dist: 0.7, dtype: 1, comp: 0.55 }],
    ['Djup syra', 'Mjuk variant för sena timmar', 'orm', { w1: 1.9, sub: 0.55, cut: 170, res: 0.66, famt: 0.34, fdec: 0.22, fdrv: 0.4, d: 0.6, s: 0.45, r: 0.08, glide: 0.08, comp: 0.4, room: 0.12, wid: 0.12 }]
  ] }
];

// Nivåer i dB, uppmätta med test/levels.mjs så att alla ljud är lika starka
export const LEVELS = {"Havsgrav": -1.8, "Kolkällare": 0.9, "Åskmoln": -4.6, "Gruvgång": -0.1, "Valsång": -2.1, "Tryckvåg": 1.4, "Detroit": -3.1, "Nattåg": -2.4, "Dimljus": -0.3, "Tjära": -3.5, "Getingbo": -1.8, "Slipsten": -3.2, "Sammet": -1.3, "Honung": 1.4, "Läderfåtölj": 0.5, "Cigarrlåda": 2.4, "Eftermiddag": -0.7, "Kyrkkaffe": 0.5, "Dragspak": -0.1, "Källarorgel": 0.6, "Knackis": 2.3, "Lördagskväll": 0.6, "Glasfiber": -0.5, "Gummisnodd": 0.3, "Klocktorn": -0.6, "Grusväg": -0.2, "Trampolin": 1.1, "Maskinrum": 0.9, "Kvack": 0.4, "Betong": -0.3, "Trapphus": 0.7, "Rökridå": -1.8, "Skankbas": 0.4, "Gul gubbe": -1.7, "Citron": -1.8, "Batterisyra": -3.9, "Djup syra": -0.8};
export const soundParams = s => ({ ...DEFAULTS, vol: LEVELS[s[0]] ?? 0, ...s[3] });
