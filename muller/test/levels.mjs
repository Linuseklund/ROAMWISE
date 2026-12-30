// Räknar ut volymen för varje ljud så att alla blir lika starka, och skriver in den i sounds.js
import { readFileSync, writeFileSync } from 'node:fs';
import { BANK, DEFAULTS } from '../sounds.js';
import { render, lufs, peak, db } from './measure.mjs';
const TARGET = -18, out = {};
for (const sec of BANK) for (const s of sec.sounds) {
  let vol = 0, l, pk;
  for (let k = 0; k < 4; k++) {
    const { L, R } = render({ ...DEFAULTS, ...s[3], vol }, { pattern: s[2], seconds: 2, sr: 48000 });
    l = lufs(L, R); pk = Math.max(peak(L), peak(R)); vol = Math.max(-24, Math.min(9, vol + TARGET - l));
  }
  out[s[0]] = Math.round(vol * 10) / 10;
  console.log(sec.id.padEnd(7), s[0].padEnd(14), 'vol', out[s[0]].toFixed(1).padStart(6), ' LUFS', l.toFixed(1), ' topp', db(pk).toFixed(1));
}
const file = new URL('../sounds.js', import.meta.url), src = readFileSync(file, 'utf8');
writeFileSync(file, src.replace(/export const LEVELS = \{[^}]*\};/, 'export const LEVELS = ' + JSON.stringify(out).replace(/,/g, ', ').replace(/:/g, ': ') + ';'));
