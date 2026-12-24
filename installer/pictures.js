// Makes the pictures for the installer, in the style of the app. Only needed when that style changes:
//     npm install playwright && npx playwright install chromium && node installer/pictures.js
const { chromium } = require('playwright');
const { readFileSync } = require('fs');
const { join } = require('path');

const width = 596, height = 432;        // what Setup shows at 100%; the last 46 are for the buttons
const sizes = { '': 1272, '-150': 994, '-100': 596 };
const themes = {
  light: { base: '#f9d5c4', glass: 'rgba(255,250,247,.62)', rim: [.95, .45], light: .6, dark: .22, shade: '#7a2a18', drop: .22,
           balls: ['#ff9f86', '#7fd8cf', '#ffd06b', '#f0abe4'] },
  dark:  { base: '#2b1c27', glass: 'rgba(58,36,52,.72)', rim: [.34, .10], light: .16, dark: .45, shade: '#0c0008', drop: .5,
           balls: ['#b14a33', '#1d7a73', '#a56a14', '#8a3f83'] },
};
const places = [[52, 36, 150], [560, 300, 168], [150, 420, 112], [470, 14, 62]];
const icon = readFileSync(join(__dirname, '../app/icon/MixPrep.svg'), 'utf8');

function picture(t, w, h) {
  const balls = places.map(([x, y, r], i) => `<circle cx="${x}" cy="${y}" r="${r}" fill="${t.balls[i]}"/>`).join('');
  const panel = 'x="12" y="12" width="572" height="366" rx="22"';
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" viewBox="0 0 ${width} ${height}" preserveAspectRatio="none">
<defs>
 <filter id="clay" x="-30%" y="-30%" width="160%" height="160%" color-interpolation-filters="sRGB">
  <feGaussianBlur in="SourceAlpha" stdDeviation="10" result="b"/><feOffset in="b" dy="8" result="o"/>
  <feFlood flood-color="${t.shade}" flood-opacity="${t.drop}"/><feComposite in2="o" operator="in" result="drop"/>
  <feOffset in="SourceAlpha" dx="-8" dy="-12" result="u"/><feGaussianBlur in="u" stdDeviation="12" result="ub"/>
  <feFlood flood-color="#3a0610" flood-opacity="${t.dark}"/><feComposite in2="ub" operator="out" result="d1"/><feComposite in="d1" in2="SourceAlpha" operator="in" result="d"/>
  <feOffset in="SourceAlpha" dx="6" dy="10" result="v"/><feGaussianBlur in="v" stdDeviation="9" result="vb"/>
  <feFlood flood-color="#fff" flood-opacity="${t.light}"/><feComposite in2="vb" operator="out" result="l1"/><feComposite in="l1" in2="SourceAlpha" operator="in" result="l"/>
  <feMerge><feMergeNode in="drop"/><feMergeNode in="SourceGraphic"/><feMergeNode in="d"/><feMergeNode in="l"/></feMerge>
 </filter>
 <filter id="blur" x="-20%" y="-20%" width="140%" height="140%" color-interpolation-filters="sRGB"><feGaussianBlur stdDeviation="26"/></filter>
 <filter id="shadow" x="-10%" y="-10%" width="120%" height="125%"><feGaussianBlur stdDeviation="8"/></filter>
 <clipPath id="panel"><rect ${panel}/></clipPath>
 <linearGradient id="rim" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fff" stop-opacity="${t.rim[0]}"/><stop offset="1" stop-color="#fff" stop-opacity="${t.rim[1]}"/></linearGradient>
</defs>
<rect width="${width}" height="${height}" fill="${t.base}"/>
${places.map(([x, y, r], i) => `<circle cx="${x}" cy="${y}" r="${r}" fill="${t.balls[i]}" filter="url(#clay)"/>`).join('')}
<rect ${panel} transform="translate(0 6)" fill="${t.shade}" opacity="${t.drop}" filter="url(#shadow)"/>
<g clip-path="url(#panel)">
 <g filter="url(#blur)"><rect x="-60" y="-60" width="716" height="552" fill="${t.base}"/>${balls}</g>
 <rect ${panel} fill="${t.glass}"/>
</g>
<rect ${panel} fill="none" stroke="url(#rim)" stroke-width="1.6"/>
</svg>`;
}

(async () => {
  const browser = await chromium.launch();
  const save = async (html, w, h, scale, name) => {
    const page = await browser.newPage({ viewport: { width: w, height: h }, deviceScaleFactor: scale });
    await page.setContent(`<style>body{margin:0;background:transparent}svg{display:block}</style>${html}`);
    await page.screenshot({ path: join(__dirname, name), omitBackground: true });
    await page.close();
  };
  for (const [name, theme] of Object.entries(themes))
    for (const [suffix, w] of Object.entries(sizes)) {
      const h = Math.round(w * height / width);
      await save(picture(theme, w, h), w, h, 1, `${name}${suffix}.png`);
    }
  // In the area to the left of the welcome text, and in the corner of the other pages.
  const inSize = (size, style = '') => icon.replace('width="512" height="512"', `width="${size}" height="${size}" style="${style}"`);
  await save(`<div style="position:relative;width:202px;height:386px">${inSize(148, 'position:absolute;left:36px;top:108px')}</div>`, 202, 386, 2, 'logo.png');
  await save(inSize(160), 160, 160, 1, 'logo-small.png');
  await browser.close();
})();
