// Лупи - талисманът на Zenys Lyptto: малък лаптоп с лице на екрана и листенце отгоре
// (листенцето = пести батерията). Различен е от Зени: квадратен, „отворен“ като лаптоп.
// lupi(pose) връща SVG. Пози: hi (маха), happy, charge (зарежда), sleep (спи).
function lupi(pose = 'hi', opts = {}) {
  const sleep = pose === 'sleep', charge = pose === 'charge', hi = pose === 'hi';
  const eyes = sleep
    ? `<path d="M70 86q10 8 20 0M110 86q10 8 20 0" stroke="#06322f" stroke-width="5" stroke-linecap="round" fill="none"/>`
    : `<g><ellipse cx="80" cy="84" rx="13" ry="15" fill="#fff"/><circle cx="${pose === 'happy' ? 80 : 83}" cy="87" r="7.5" fill="#06222a"/><circle cx="${pose === 'happy' ? 83 : 86}" cy="83" r="2.6" fill="#fff"/></g>
       <g><ellipse cx="120" cy="84" rx="13" ry="15" fill="#fff"/><circle cx="${pose === 'happy' ? 120 : 123}" cy="87" r="7.5" fill="#06222a"/><circle cx="${pose === 'happy' ? 123 : 126}" cy="83" r="2.6" fill="#fff"/></g>`;
  const mouth = sleep ? `<ellipse cx="100" cy="108" rx="5" ry="4" fill="#06322f"/>`
    : pose === 'happy' || hi ? `<path d="M86 104q14 14 28 0" stroke="#06322f" stroke-width="5" stroke-linecap="round" fill="#0b5f57"/>`
    : `<path d="M88 106q12 9 24 0" stroke="#06322f" stroke-width="5" stroke-linecap="round" fill="none"/>`;
  const armR = hi
    ? `<path class="lupi-wave" d="M158 146q20-10 22-34" stroke="#14b8a6" stroke-width="10" stroke-linecap="round" fill="none"/><circle cx="180" cy="110" r="7" fill="#5eead4"/>`
    : `<path d="M158 150q16 4 18 18" stroke="#14b8a6" stroke-width="10" stroke-linecap="round" fill="none"/>`;
  const extra = sleep
    ? `<text x="150" y="40" font-family="Inter,Arial,sans-serif" font-weight="900" font-size="22" fill="#99f6e4">z</text><text x="166" y="22" font-family="Inter,Arial,sans-serif" font-weight="900" font-size="15" fill="#99f6e4" opacity=".7">z</text>`
    : charge ? `<path d="M168 28l-14 22h11l-8 20 20-26h-12l9-16z" fill="#fde047" stroke="#a16207" stroke-width="2" stroke-linejoin="round"/>` : '';
  const bat = charge ? 3 : sleep ? 1 : 2;
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 200 200" width="${opts.size || 200}" height="${opts.size || 200}">
<defs>
 <linearGradient id="lid" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#5eead4"/><stop offset=".55" stop-color="#14b8a6"/><stop offset="1" stop-color="#0e7490"/></linearGradient>
 <linearGradient id="scr" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ccfbf1"/><stop offset="1" stop-color="#99f6e4"/></linearGradient>
 <linearGradient id="base" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#2dd4bf"/><stop offset="1" stop-color="#0f766e"/></linearGradient>
 <radialGradient id="sh" cx=".5" cy=".5" r=".5"><stop offset="0" stop-color="#000" stop-opacity=".35"/><stop offset="1" stop-color="#000" stop-opacity="0"/></radialGradient>
</defs>
<ellipse cx="100" cy="190" rx="56" ry="7" fill="url(#sh)"/>
<g class="lupi-body">
 <!-- листенце -->
 <path d="M100 38c-2-14 6-24 20-26-1 14-8 24-20 26z" fill="#4ade80" stroke="#166534" stroke-width="2.5" stroke-linejoin="round"/>
 <path d="M100 38q6-10 14-20" stroke="#166534" stroke-width="2" fill="none" stroke-linecap="round"/>
 <path d="M100 44v-8" stroke="#0f766e" stroke-width="4" stroke-linecap="round"/>
 <!-- капак (екранът е лицето) -->
 <rect x="42" y="42" width="116" height="96" rx="20" fill="url(#lid)" stroke="#0b4f4a" stroke-width="3"/>
 <rect x="54" y="53" width="92" height="74" rx="13" fill="url(#scr)"/>
 <circle cx="66" cy="102" r="7" fill="#fda4af" opacity=".75"/><circle cx="134" cy="102" r="7" fill="#fda4af" opacity=".75"/>
 ${eyes}${mouth}
 <!-- батерийка в ъгъла на екрана -->
 <g transform="translate(124 59)"><rect width="16" height="8" rx="2" fill="none" stroke="#0f766e" stroke-width="1.6"/><rect x="16.5" y="2.5" width="1.8" height="3" fill="#0f766e"/>${[0, 1, 2].slice(0, bat).map(i => `<rect x="${2 + i * 4.6}" y="2" width="3.4" height="4" fill="#0f766e"/>`).join('')}</g>
 <!-- клавиатура (тялото) -->
 <path d="M34 140h132l10 22a8 8 0 0 1-7 11H31a8 8 0 0 1-7-11z" fill="url(#base)" stroke="#0b4f4a" stroke-width="3" stroke-linejoin="round"/>
 ${[0, 1, 2, 3, 4, 5, 6, 7].map(i => `<rect x="${48 + i * 13.5}" y="146" width="9" height="5" rx="1.5" fill="#0b4f4a" opacity=".45"/>`).join('')}
 ${[0, 1, 2, 3, 4, 5, 6].map(i => `<rect x="${54 + i * 13.5}" y="154" width="9" height="5" rx="1.5" fill="#0b4f4a" opacity=".45"/>`).join('')}
 <rect x="86" y="162" width="28" height="7" rx="2.5" fill="#99f6e4" opacity=".7"/>
 <!-- ръце и крачета -->
 <path d="M42 150q-16 4-18 18" stroke="#14b8a6" stroke-width="10" stroke-linecap="round" fill="none"/>
 ${armR}
 <rect x="62" y="172" width="20" height="14" rx="7" fill="#0f766e"/><rect x="118" y="172" width="20" height="14" rx="7" fill="#0f766e"/>
 ${extra}
</g>
</svg>`;
}
module.exports = { lupi };
if (require.main === module) {
  const fs = require('fs'), path = require('path');
  const out = path.resolve(__dirname, '../artwork/lupi');
  fs.mkdirSync(out, { recursive: true });
  for (const p of ['hi', 'happy', 'charge', 'sleep']) fs.writeFileSync(path.join(out, `lupi-${p}.svg`), lupi(p));
  console.log('готово:', out);
}
