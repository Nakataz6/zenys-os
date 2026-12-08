// Zenys OS - логата на изданията (Home, Pro, Lite, Lyptto) за екрана при стартиране (Plymouth).
// Всяко издание има своя форма и цветове; логото заменя надписа „Zenys“, а Зени изскача иззад него.
// Употреба: node tools/make-edition-logos.js   (нужен е Playwright с Chromium)
// Записва: includes.chroot/usr/share/plymouth/themes/<тема>/zenys.png (440x300, прозрачен фон)
//          и docs/assets/logos/<издание>.png (за сайта)
const { chromium } = require('playwright');
const fs = require('fs');
const path = require('path');
const ROOT = path.resolve(__dirname, '..');

// Z като път в кутия 100x100 (дебел, със заоблени краища)
const Z = (sw, col) => `<path d="M30 30H70L30 70H70" fill="none" stroke="${col}" stroke-width="${sw}" stroke-linecap="round" stroke-linejoin="round"/>`;

const LOGOS = {
  // Home: кръгло „слънце“ в синьо и злато (като вълните на тапета), с покривче над Z
  home: { theme: 'zenys', label: 'HOME', labelCol: '#ffd45c', glow: 'rgba(255,170,50,.75)', svg: `
    <defs><radialGradient id="g" cx=".35" cy=".3" r=".8"><stop offset="0" stop-color="#7cc0ff"/><stop offset=".45" stop-color="#246eff"/><stop offset="1" stop-color="#0b2a7a"/></radialGradient>
    <linearGradient id="rim" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fff1b8"/><stop offset=".5" stop-color="#f2a91c"/><stop offset="1" stop-color="#c97a06"/></linearGradient></defs>
    <circle cx="50" cy="50" r="46" fill="url(#rim)"/><circle cx="50" cy="50" r="41" fill="url(#g)"/>
    <ellipse cx="40" cy="26" rx="22" ry="10" fill="#fff" opacity=".22"/>
    <path d="M33 27L50 15L67 27" fill="none" stroke="#ffd45c" stroke-width="6" stroke-linecap="round" stroke-linejoin="round"/>
    <g transform="translate(0 6)">${Z(11, '#fff')}</g>` },
  // Pro: шестоъгълник от графит с неонов ръб (виолетово -> циан), като тапета на Pro
  pro: { theme: 'zenys-pro', label: 'PRO', labelCol: '#c4b5fd', glow: 'rgba(139,92,246,.8)', svg: `
    <defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#1d2133"/><stop offset="1" stop-color="#0a0c16"/></linearGradient>
    <linearGradient id="n" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#a78bfa"/><stop offset="1" stop-color="#22d3ee"/></linearGradient></defs>
    <path d="M50 4L90 27V73L50 96L10 73V27Z" fill="url(#g)" stroke="url(#n)" stroke-width="4" stroke-linejoin="round"/>
    <path d="M50 13L82 31.5V68.5L50 87L18 68.5V31.5Z" fill="none" stroke="#ffffff" stroke-opacity=".08" stroke-width="2"/>
    ${Z(10, 'url(#n)')}` },
  // Lite: меко листо-перо в лилаво и корал (леко като изданието), тънко Z
  lite: { theme: 'zenys-lite', label: 'LITE', labelCol: '#ffb199', glow: 'rgba(255,138,101,.75)', svg: `
    <defs><linearGradient id="g" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#a78bfa"/><stop offset=".55" stop-color="#e879a9"/><stop offset="1" stop-color="#ff8a65"/></linearGradient></defs>
    <path d="M50 4C80 4 96 20 96 50C96 80 80 96 50 96C20 96 4 80 4 50C4 20 20 4 50 4Z" fill="url(#g)" transform="rotate(45 50 50) scale(.92) translate(4.3 4.3)"/>
    <path d="M22 80Q50 52 80 20" fill="none" stroke="#fff" stroke-opacity=".28" stroke-width="2.5" stroke-linecap="round"/>
    ${Z(8, '#fff')}` },
  // Lyptto: екран на лаптоп в тюркоаз, с основа отдолу
  lyptto: { theme: 'zenys-lyptto', label: 'LYPTTO', labelCol: '#5eead4', glow: 'rgba(20,184,166,.8)', svg: `
    <defs><linearGradient id="g" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#5eead4"/><stop offset=".55" stop-color="#14b8a6"/><stop offset="1" stop-color="#0e7490"/></linearGradient></defs>
    <rect x="10" y="10" width="80" height="62" rx="12" fill="url(#g)"/>
    <rect x="17" y="17" width="66" height="48" rx="8" fill="#042f2e" opacity=".35"/>
    <path d="M4 80H96L90 90H10Z" fill="#2dd4bf"/>
    <g transform="translate(25 13) scale(.5)">${Z(16, '#fff')}</g>` },
};

const page = (l) => `<!doctype html><meta charset="utf-8"><style>
html,body{margin:0;background:transparent}
.box{width:440px;height:300px;display:flex;flex-direction:column;align-items:center;justify-content:flex-start;padding-top:8px;box-sizing:border-box}
svg{width:200px;height:200px;filter:drop-shadow(0 0 22px ${l.glow}) drop-shadow(0 10px 18px rgba(0,0,0,.45))}
.t{margin-top:10px;font:900 46px/1 Inter,"Segoe UI",Arial,sans-serif;letter-spacing:12px;padding-left:12px;color:#fff;
   text-shadow:0 0 18px ${l.glow},0 4px 14px rgba(0,0,0,.5)}
.t span{color:${l.labelCol}}
</style><div class="box"><svg viewBox="0 0 100 100" xmlns="http://www.w3.org/2000/svg">${l.svg}</svg>
<div class="t"><span>${l.label}</span></div></div>`;

(async () => {
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 440, height: 300 } });
  const site = path.join(ROOT, 'docs/assets/logos');
  fs.mkdirSync(site, { recursive: true });
  for (const [ed, l] of Object.entries(LOGOS)) {
    await p.setContent(page(l));
    await p.waitForTimeout(150);
    const dir = path.join(ROOT, 'includes.chroot/usr/share/plymouth/themes', l.theme);
    fs.mkdirSync(dir, { recursive: true });
    await p.screenshot({ path: path.join(dir, 'zenys.png'), omitBackground: true });
    await p.screenshot({ path: path.join(site, ed + '.png'), omitBackground: true });
    console.log(ed, '->', path.join(dir, 'zenys.png'));
  }
  await b.close();
})();
