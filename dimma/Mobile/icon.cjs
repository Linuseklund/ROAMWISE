// Draws the home screen icon: fog ridges on a phosphor tube, set in a brushed metal frame.
//   node Mobile/icon.cjs        (needs Playwright)
const { chromium } = require('playwright'), fs = require('fs'), path = require('path');
const bell = (x, at, wide) => Math.exp(-(((x - at) / wide) ** 2));
const ridges = [
  { base: 600, peaks: [[500, 200, 270], [790, 120, 120], [240, 130, 130]], line: .34, width: 9 },
  { base: 690, peaks: [[430, 150, 290], [690, 130, 200]], line: .5, width: 11 },
  { base: 770, peaks: [[600, 170, 330], [300, 120, 150]], line: .72, width: 13 },
  { base: 880, peaks: [[390, 120, 330], [650, 125, 290]], line: 1, width: 20 }
].map(r => ({ ...r, d: Array.from({ length: 129 }, (_, i) => { const x = i * 8; return `${i ? 'L' : 'M'}${x} ${(r.base - r.peaks.reduce((s, [at, wide, high]) => s + high * bell(x, at, wide), 0)).toFixed(1)}`; }).join('') }));
const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024"><defs>
  <linearGradient id="metal" x2="0" y2="1"><stop stop-color="#f1eee2"/><stop offset=".5" stop-color="#cfccbf"/><stop offset="1" stop-color="#a8a497"/></linearGradient>
  <filter id="brush" x="0" y="0" width="1" height="1"><feTurbulence type="fractalNoise" baseFrequency=".003 .5" numOctaves="2" seed="7"/><feColorMatrix values="0 0 0 0 .12  0 0 0 0 .11  0 0 0 0 .08  .9 0 0 0 -.3"/></filter>
  <radialGradient id="tube" cx=".5" cy=".36" r=".8"><stop stop-color="#1f4a2b"/><stop offset=".55" stop-color="#0e2415"/><stop offset="1" stop-color="#050c07"/></radialGradient>
  <radialGradient id="halo"><stop stop-color="#ff8a3a" stop-opacity=".75"/><stop offset=".45" stop-color="#ff8a3a" stop-opacity=".2"/><stop offset="1" stop-color="#ff8a3a" stop-opacity="0"/></radialGradient>
  <radialGradient id="lamp" cx=".4" cy=".35"><stop stop-color="#ffd9a0"/><stop offset=".45" stop-color="#ff9d4a"/><stop offset="1" stop-color="#f0711f"/></radialGradient>
  <linearGradient id="shine" x2=".5" y2="1"><stop stop-color="#fff" stop-opacity=".2"/><stop offset=".6" stop-color="#fff" stop-opacity="0"/></linearGradient>
  <filter id="glow" x="-10%" y="-40%" width="120%" height="180%"><feGaussianBlur stdDeviation="16"/></filter>
  <clipPath id="glass"><rect x="82" y="82" width="860" height="860" rx="170"/></clipPath></defs>
  <rect width="1024" height="1024" fill="url(#metal)"/><rect width="1024" height="1024" filter="url(#brush)" opacity=".55"/>
  <rect x="66" y="70" width="892" height="892" rx="186" fill="#fff" opacity=".7"/><rect x="64" y="62" width="896" height="896" rx="186" fill="#171612"/>
  <g clip-path="url(#glass)"><rect x="82" y="82" width="860" height="860" fill="url(#tube)"/>
    <circle cx="540" cy="290" r="340" fill="url(#halo)"/><circle cx="540" cy="282" r="124" fill="url(#lamp)"/>
    ${ridges.map((r, i) => `<linearGradient id="r${i}" gradientUnits="userSpaceOnUse" y1="${r.base - 330}" x2="0" y2="${r.base + 90}"><stop stop-color="${['#1d4a2c', '#215433', '#26613b', '#3c8a55'][i]}"/><stop offset="1" stop-color="#07120b"/></linearGradient>
    <path d="${r.d}L1024 1024L0 1024Z" fill="url(#r${i})"/><path d="${r.d}" fill="none" stroke="#9fe88f" stroke-width="${r.width * 2}" opacity="${r.line * .55}" filter="url(#glow)"/><path d="${r.d}" fill="none" stroke="${i === 3 ? '#dcffd2' : '#9fe88f'}" stroke-width="${r.width}" opacity="${r.line}"/>`).join('\n    ')}
    <path d="M82 82H942V300C700 330 330 420 82 640Z" fill="url(#shine)"/></g></svg>`;
(async () => {
  const browser = await chromium.launch(), web = path.join(__dirname, 'web');
  for (const [size, file] of [[1024, path.join(__dirname, 'iphone/App/Assets.xcassets/AppIcon.appiconset/icon.png')], [512, path.join(web, 'icon-512.png')], [180, path.join(web, 'icon-180.png')]]) {
    const page = await browser.newPage({ viewport: { width: 1024, height: 1024 } });
    await page.setContent(`<style>body{margin:0}svg{display:block;width:${size}px;height:${size}px}</style>${svg}`);
    fs.writeFileSync(file, await page.screenshot({ clip: { x: 0, y: 0, width: size, height: size } }));
  }
  await browser.close();
})();
