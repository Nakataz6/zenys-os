// Zenys OS - логата на изданията (Home, Pro, Lite, Lyptto) за екрана при стартиране (Plymouth).
// Всяко издание има свой символ (без Z) върху медальон: изгрев, диамант, перо и бриз; логото заменя надписа „Zenys“, а Зени изскача иззад него.
// Употреба: node tools/make-edition-logos.js   (нужен е Playwright с Chromium)
// Записва: includes.chroot/usr/share/plymouth/themes/<тема>/zenys.png (440x340, само символът, прозрачен фон)
//          spinner.png (въртящият се кръг отдолу, в цвета на изданието)
//          и docs/assets/logos/<издание>.png (за сайта)
const { chromium } = require('playwright');
const fs = require('fs');
const path = require('path');
const ROOT = path.resolve(__dirname, '..');


const LOGOS = {
  // Home: изгрев - златно слънце с лъчи, което изгрява над сини вълни (кодовото име е „Изгрев“)
  home: { disc: ['#0d1f52', '#1a3a8f', '#ffc94a'], theme: 'zenys', label: 'HOME', labelCol: '#ffd45c', glow: 'rgba(255,170,50,.75)', svg: `
    <defs><radialGradient id="sun" cx=".5" cy=".4" r=".6"><stop offset="0" stop-color="#fff6cf"/><stop offset=".45" stop-color="#ffd45c"/><stop offset="1" stop-color="#f08a12"/></radialGradient>
    <linearGradient id="w1" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#4f9bff"/><stop offset="1" stop-color="#123a9c"/></linearGradient>
    <clipPath id="c"><rect x="0" y="0" width="100" height="66"/></clipPath></defs>
    <g stroke="#ffc94a" stroke-width="4.5" stroke-linecap="round">
      <path d="M50 8V18"/><path d="M22 20L28.5 27"/><path d="M78 20L71.5 27"/><path d="M8 44H18"/><path d="M82 44H92"/><path d="M33 12L36.5 21"/><path d="M67 12L63.5 21"/></g>
    <circle cx="50" cy="62" r="30" fill="url(#sun)" clip-path="url(#c)"/>
    <path d="M6 66C22 58 34 58 50 66S78 74 94 66V80C78 88 64 80 50 74S22 70 6 78Z" fill="url(#w1)"/>
    <path d="M6 66C22 58 34 58 50 66S78 74 94 66" fill="none" stroke="#ffd45c" stroke-width="3" stroke-linecap="round"/>
    <path d="M14 86C28 80 40 82 50 86S74 92 86 86" fill="none" stroke="#7cc0ff" stroke-width="3.5" stroke-linecap="round" opacity=".85"/>` },
  // Pro: диамант с фасети, неон от виолетово към циан (сила и точност)
  pro: { disc: ['#151a2e', '#0a0c16', '#8b5cf6'], theme: 'zenys-pro', label: 'PRO', labelCol: '#c4b5fd', glow: 'rgba(139,92,246,.8)', svg: `
    <defs><linearGradient id="n" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#c4b5fd"/><stop offset=".5" stop-color="#8b5cf6"/><stop offset="1" stop-color="#22d3ee"/></linearGradient>
    <linearGradient id="f1" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#a78bfa"/><stop offset="1" stop-color="#4c1d95"/></linearGradient>
    <linearGradient id="f2" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#67e8f9"/><stop offset="1" stop-color="#0e7490"/></linearGradient></defs>
    <path d="M28 16H72L92 38L50 92L8 38Z" fill="#141827"/>
    <path d="M8 38H92L72 16H28Z" fill="url(#f1)" opacity=".9"/>
    <path d="M28 16L38 38L50 16L62 38L72 16" fill="none" stroke="#fff" stroke-opacity=".35" stroke-width="1.5"/>
    <path d="M38 38L50 92L62 38" fill="url(#f2)" opacity=".85"/>
    <path d="M8 38L50 92L38 38Z" fill="#6d28d9" opacity=".75"/><path d="M92 38L50 92L62 38Z" fill="#0891b2" opacity=".75"/>
    <path d="M28 16H72L92 38L50 92L8 38Z" fill="none" stroke="url(#n)" stroke-width="3.5" stroke-linejoin="round"/>
    <path d="M30 20L36 22" stroke="#fff" stroke-width="3" stroke-linecap="round" opacity=".8"/>` },
  // Lite: перо - леко като изданието, в лилаво и корал
  lite: { disc: ['#4b3a8c', '#2a1f5c', '#ff9f80'], theme: 'zenys-lite', label: 'LITE', labelCol: '#ffb199', glow: 'rgba(255,138,101,.75)', svg: `
    <defs><linearGradient id="g" x1="0" y1="1" x2="1" y2="0"><stop offset="0" stop-color="#ff8a65"/><stop offset=".5" stop-color="#e879a9"/><stop offset="1" stop-color="#a78bfa"/></linearGradient></defs>
    <path d="M84 8C56 10 30 28 24 58C22 68 24 76 26 80C40 80 62 70 74 50C82 37 86 22 84 8Z" fill="url(#g)"/>
    <path d="M26 80L12 94" stroke="#ffd2c4" stroke-width="4" stroke-linecap="round"/>
    <path d="M26 80C40 60 56 40 80 14" fill="none" stroke="#fff" stroke-width="2.6" stroke-linecap="round" opacity=".85"/>
    <g stroke="#fff" stroke-width="1.6" stroke-linecap="round" opacity=".45" fill="none">
      <path d="M36 66L30 56"/><path d="M44 56L37 44"/><path d="M53 46L47 33"/><path d="M62 36L57 24"/>
      <path d="M36 66L48 66"/><path d="M44 56L58 55"/><path d="M53 46L66 43"/><path d="M62 36L73 31"/></g>
    <path d="M70 40C74 41 77 40 79 38" stroke="#fff" stroke-width="2" stroke-linecap="round" opacity=".6" fill="none"/>` },
  // Lyptto: бриз - тюркоазени вихри на вятъра (като тапета „Бриз“), лекота и свобода в движение
  lyptto: { disc: ['#0b3b45', '#06222a', '#2dd4bf'], theme: 'zenys-lyptto', label: 'LYPTTO', labelCol: '#5eead4', glow: 'rgba(20,184,166,.8)', svg: `
    <defs><linearGradient id="g" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#99f6e4"/><stop offset=".5" stop-color="#2dd4bf"/><stop offset="1" stop-color="#0891b2"/></linearGradient></defs>
    <g fill="none" stroke="url(#g)" stroke-linecap="round">
      <path d="M8 36H62C74 36 80 28 78 20C76 12 66 10 60 16C56 20 58 26 62 27" stroke-width="7"/>
      <path d="M8 54H80C90 54 96 62 94 70C92 78 82 80 76 74C72 70 74 64 78 63" stroke-width="7"/>
      <path d="M20 72H52C60 72 64 78 62 84C60 89 54 90 50 87" stroke-width="5.5" opacity=".8"/></g>
    <circle cx="30" cy="20" r="3" fill="#ccfbf1" opacity=".8"/><circle cx="18" cy="86" r="2.4" fill="#ccfbf1" opacity=".6"/>` },
  // Lyppo Security: щит с команден ред „>_“ и писти на платка, неоново зелено върху черно (защита и тестване)
  security: { disc: ['#0a1d13', '#020806', '#22c55e'], theme: 'zenys-security', label: 'SECURITY', labelCol: '#86efac', glow: 'rgba(34,197,94,.8)', icon: 'zenys-security-logo', svg: `
    <defs><linearGradient id="n" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#bbf7d0"/><stop offset=".5" stop-color="#22c55e"/><stop offset="1" stop-color="#14b8a6"/></linearGradient>
    <linearGradient id="f" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#0f2a1b"/><stop offset="1" stop-color="#03100a"/></linearGradient></defs>
    <g stroke="#22c55e" stroke-width="2" stroke-linecap="round" fill="none" opacity=".75">
      <path d="M50 2V8"/><path d="M8 30H16"/><path d="M84 30H92"/><path d="M4 30L8 30"/></g>
    <circle cx="50" cy="2.5" r="2.4" fill="#86efac"/><circle cx="6" cy="30" r="2.4" fill="#86efac"/><circle cx="94" cy="30" r="2.4" fill="#86efac"/>
    <path d="M50 9L84 20V46C84 69 69 84 50 92C31 84 16 69 16 46V20Z" fill="url(#f)"/>
    <path d="M50 9L84 20V46C84 69 69 84 50 92C31 84 16 69 16 46V20Z" fill="none" stroke="url(#n)" stroke-width="4" stroke-linejoin="round"/>
    <path d="M50 17L76 25.5V46C76 63.5 65 75.5 50 82.5" fill="none" stroke="#22c55e" stroke-width="1.4" opacity=".45"/>
    <path d="M33 37L46 49L33 61" fill="none" stroke="#4ade80" stroke-width="6.5" stroke-linecap="round" stroke-linejoin="round"/>
    <path d="M51 63H67" stroke="#bbf7d0" stroke-width="6.5" stroke-linecap="round"/>` },
};

const page = (l) => `<!doctype html><meta charset="utf-8"><style>
html,body{margin:0;background:transparent}
.box{width:440px;height:340px;display:flex;flex-direction:column;align-items:center;justify-content:flex-start;padding-top:8px;box-sizing:border-box}
svg{width:310px;height:310px;filter:drop-shadow(0 0 22px ${l.glow}) drop-shadow(0 10px 18px rgba(0,0,0,.45))}
.t{margin-top:10px;font:900 46px/1 Inter,"Segoe UI",Arial,sans-serif;letter-spacing:12px;padding-left:12px;color:#fff;
   text-shadow:0 0 18px ${l.glow},0 4px 14px rgba(0,0,0,.5)}
.t span{color:${l.labelCol}}
</style><div class="box"><svg viewBox="0 0 100 100" xmlns="http://www.w3.org/2000/svg"><defs><radialGradient id="disc" cx=".4" cy=".3" r=".8"><stop offset="0" stop-color="${l.disc[0]}"/><stop offset="1" stop-color="${l.disc[1]}"/></radialGradient></defs><circle cx="50" cy="50" r="47" fill="url(#disc)" stroke="${l.disc[2]}" stroke-width="3"/><ellipse cx="42" cy="22" rx="24" ry="9" fill="#fff" opacity=".07"/><g transform="translate(17 17) scale(.66)">${l.svg}</g></svg></div>`;

(async () => {
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 440, height: 340 } });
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
    if (l.icon) {
      const ip = await b.newPage({ viewport: { width: 512, height: 512 } });
      await ip.setContent(page(l).replace('.box{width:440px;height:340px', '.box{width:512px;height:512px').replace('padding-top:8px', 'padding-top:0;justify-content:center')
        .replace('svg{width:310px;height:310px;filter:drop-shadow(0 0 22px ' + l.glow + ') drop-shadow(0 10px 18px rgba(0,0,0,.45))}', 'svg{width:496px;height:496px}'));
      await ip.waitForTimeout(150);
      const big = path.join(ROOT, 'artwork', l.icon + '-512.png');
      await ip.screenshot({ path: big, omitBackground: true });
      await ip.close();
      console.log('икона ->', big);
    }
  }
  await b.close();
})();
