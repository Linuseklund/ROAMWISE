// Draws the icon for the home screen and the Mac: the app's own meter under warm light, with fog ridges printed on the dial.
//   node Mobile/icon.cjs        (needs Playwright)
const { chromium } = require('playwright'), fs = require('fs'), path = require('path');
const plate = seed => `<linearGradient id="metal" x2="0" y2="1"><stop stop-color="#e6e3d6"/><stop offset=".5" stop-color="#c9c6ba"/><stop offset="1" stop-color="#9d998c"/></linearGradient>
  <linearGradient id="screw" x2=".6" y2="1"><stop stop-color="#f4f1e6"/><stop offset=".5" stop-color="#b9b5a8"/><stop offset="1" stop-color="#79756a"/></linearGradient>
  <filter id="brush" x="0" y="0" width="1" height="1"><feTurbulence type="fractalNoise" baseFrequency=".003 .45" numOctaves="3" seed="${seed}"/><feColorMatrix values="0 0 0 0 .1  0 0 0 0 .09  0 0 0 0 .07  1.3 0 0 0 -.42"/></filter>
  <filter id="grain" x="0" y="0" width="1" height="1"><feTurbulence type="fractalNoise" baseFrequency=".7" numOctaves="2" seed="3"/><feColorMatrix values="0 0 0 0 .25  0 0 0 0 .17  0 0 0 0 .05  0 .9 0 0 -.38"/></filter>
  <filter id="soft" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="20"/></filter><filter id="haze" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="9"/></filter>`;
const metal = `<rect width="1024" height="1024" fill="url(#metal)"/><rect width="1024" height="1024" filter="url(#brush)" opacity=".8"/>`;
const screw = (x, y, a) => `<g transform="translate(${x} ${y})"><circle r="38" cy="7" opacity=".5" filter="url(#haze)"/><circle r="36" fill="#57534a"/><circle r="32" fill="url(#screw)"/><g transform="rotate(${a})"><rect x="-29" y="-5.5" width="58" height="11" rx="2" fill="#1d1b17"/><rect x="-29" y="5.5" width="58" height="2.5" fill="#fff" opacity=".5"/></g></g>`;
const pivot = [512, 905], R = 560, at = (turn, r) => { const a = turn * Math.PI / 180; return `${(pivot[0] + r * Math.sin(a)).toFixed(1)} ${(pivot[1] - r * Math.cos(a)).toFixed(1)}`; };
const arc = (a, b, r, ink, width) => `<path d="M${at(a, r)}A${r} ${r} 0 0 1 ${at(b, r)}" fill="none" stroke="${ink}" stroke-width="${width}"/>`;
const bell = (x, a, wide) => Math.exp(-(((x - a) / wide) ** 2));
const ridge = (base, peaks) => `M0 1024${Array.from({ length: 65 }, (_, i) => `L${i * 16} ${(base - peaks.reduce((s, [a, wide, high]) => s + high * bell(i * 16, a, wide), 0)).toFixed(1)}`).join('')}L1024 1024Z`;
const ridges = [[ridge(770, [[640, 170, 130], [300, 130, 70]]), '#9bb5a0'], [ridge(820, [[360, 150, 150], [800, 130, 90]]), '#5f958c'], [ridge(880, [[590, 170, 150], [230, 110, 70]]), '#2f6f6b']];
const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024"><defs>${plate(7)}
  <radialGradient id="paper" cx=".5" cy=".95" r="1"><stop stop-color="#fff3c9"/><stop offset=".55" stop-color="#f3dfa6"/><stop offset="1" stop-color="#cba85f"/></radialGradient>
  <linearGradient id="frame" x2=".3" y2="1"><stop stop-color="#45413a"/><stop offset=".35" stop-color="#211f1b"/><stop offset="1" stop-color="#0d0c0a"/></linearGradient>
  <linearGradient id="fog" x2="0" y2="1"><stop stop-color="#f6e6b4" stop-opacity="0"/><stop offset="1" stop-color="#f6e6b4" stop-opacity=".85"/></linearGradient>
  <linearGradient id="shine" x2=".7" y2="1"><stop stop-color="#fff" stop-opacity=".5"/><stop offset=".5" stop-color="#fff" stop-opacity=".06"/></linearGradient>
  <radialGradient id="cap" cx=".4" cy=".3" r=".8"><stop stop-color="#55514a"/><stop offset="1" stop-color="#100f0d"/></radialGradient>
  <clipPath id="dial"><rect x="128" y="150" width="768" height="700" rx="62"/></clipPath></defs>${metal}
  <rect x="66" y="98" width="892" height="840" rx="128" opacity=".6" filter="url(#soft)"/><rect x="66" y="74" width="892" height="852" rx="128" fill="url(#frame)"/><rect x="69" y="77" width="886" height="846" rx="125" fill="none" stroke="#a39e90" stroke-opacity=".45" stroke-width="5"/>
  <rect x="114" y="136" width="796" height="728" rx="74"/>
  <g clip-path="url(#dial)"><rect x="128" y="150" width="768" height="700" fill="url(#paper)"/>
    ${ridges.map(([d, ink]) => `<path d="${d}" fill="${ink}"/><rect x="128" y="690" width="768" height="190" fill="url(#fog)" opacity=".5"/>`).join('')}
    ${arc(-36, 15, R, '#1d1b17', 13)}${arc(15, 36, R - 9, '#b5310d', 32)}
    ${[-36, -26, -16, -6, 4].map(t => `<path d="M${at(t, R)}L${at(t, R + 52)}" stroke="#1d1b17" stroke-width="15"/>`).join('')}${[15, 25.5, 36].map(t => `<path d="M${at(t, R)}L${at(t, R + 52)}" stroke="#b5310d" stroke-width="15"/>`).join('')}
    <rect x="128" y="150" width="768" height="700" filter="url(#grain)" opacity=".5"/>
    <path d="M${at(7, 0)}L${at(7, 640)}" stroke="#3a2808" stroke-width="18" opacity=".45" transform="translate(20 16)" filter="url(#haze)"/><path d="M${at(7, 0)}L${at(7, 640)}" stroke="#171612" stroke-width="15"/>
    <circle cx="512" cy="905" r="135" fill="url(#cap)"/>
    <rect x="128" y="150" width="768" height="700" rx="62" fill="none" stroke="#2a1a00" stroke-width="40" opacity=".55" filter="url(#haze)"/>
    <path d="M128 150H820L330 850H128Z" fill="url(#shine)" opacity=".55"/></g></svg>`;
const mac = `<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024"><defs><filter id="drop" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="14"/></filter><clipPath id="body"><rect x="100" y="100" width="824" height="824" rx="185"/></clipPath></defs><rect x="100" y="112" width="824" height="824" rx="185" opacity=".4" filter="url(#drop)"/><g clip-path="url(#body)"><g transform="translate(100 100) scale(.8047)">${svg.replace(/^<svg[^>]*>|<\/svg>$/g, '')}</g></g><rect x="102" y="102" width="820" height="820" rx="183" fill="none" stroke="#fff" stroke-opacity=".35" stroke-width="3"/></svg>`;
(async () => {
  const browser = await chromium.launch(), web = path.join(__dirname, 'web');
  for (const [size, file] of [[1024, path.join(__dirname, 'iphone/App/Assets.xcassets/AppIcon.appiconset/icon.png')], [512, path.join(web, 'icon-512.png')], [180, path.join(web, 'icon-180.png')]]) {
    const page = await browser.newPage({ viewport: { width: 1024, height: 1024 } });
    await page.setContent(`<style>body{margin:0}svg{display:block;width:${size}px;height:${size}px}</style>${svg}`);
    fs.writeFileSync(file, await page.screenshot({ clip: { x: 0, y: 0, width: size, height: size } }));
  }
  const page = await browser.newPage({ viewport: { width: 1024, height: 1024 } });
  await page.setContent(`<style>body{margin:0}svg{display:block}</style>${mac}`); fs.writeFileSync(path.join(__dirname, '../App/icon.png'), await page.screenshot({ omitBackground: true }));
  await browser.close();
})();
