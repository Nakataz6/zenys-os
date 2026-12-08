// Zenys Lyptto - макети на дизайна за сайта (работен плот, стартиране, вход, тъчпад, тапети).
// Употреба: node tools/make-mockups-lyptto.js   (нужен е Playwright с Chromium)
// Записва в docs/assets/lyptto/: <име>.jpg (1600x900) и <име>-s.jpg (640x360)
const { chromium } = require('playwright');
const fs = require('fs');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');
const OUT = path.join(ROOT, 'docs/assets/lyptto');
const img = p => 'data:image/' + (p.endsWith('.png') ? 'png' : 'jpeg') + ';base64,' + fs.readFileSync(path.join(ROOT, p)).toString('base64');
const WALL = img('includes.chroot/usr/share/wallpapers/ZenysLyptto/contents/images/1920x1080.jpg');
const { lupi } = require('./lupi');
const LOGO = img('docs/assets/logo-z.png');
// Лупи - талисманът на Lyptto (tools/lupi.js): лаптопче с лице на екрана
const LUPI = (pose, size) => lupi(pose, { size });

const CSS = `*{box-sizing:border-box;margin:0}body{width:1600px;height:900px;overflow:hidden;font-family:Inter,"Segoe UI",Roboto,system-ui,sans-serif;color:#fff;background:#0a1030}
.wall{position:absolute;inset:0;background:url(${WALL}) center/cover}
.glass{background:rgba(10,22,48,.72);backdrop-filter:blur(18px);border:1px solid rgba(255,255,255,.12);border-radius:16px;box-shadow:0 30px 70px -20px rgba(0,0,0,.6)}
.bar{position:absolute;left:0;right:0;bottom:0;height:50px;background:rgba(8,16,38,.82);backdrop-filter:blur(14px);border-top:1px solid rgba(255,255,255,.08);display:flex;align-items:center;justify-content:center;gap:12px}
.ic{width:34px;height:34px;border-radius:9px;display:grid;place-items:center;font-size:18px}
.tray{position:absolute;right:16px;top:0;bottom:0;display:flex;align-items:center;gap:14px;font-size:13px;color:#dff}
.tray .clock{text-align:right;line-height:1.25}
.z{width:34px;height:34px;border-radius:50%;background:radial-gradient(circle at 35% 30%,#5eead4,#0d9488 60%,#134e4a);display:grid;place-items:center;font-weight:900;font-size:18px;box-shadow:0 0 0 3px rgba(45,212,191,.25)}
.on{background:rgba(255,255,255,.12)}`;

const tray = (pct = 78) => `<div class="tray"><span>📶</span><span>🔊</span><span style="display:flex;gap:6px;align-items:center"><svg width="26" height="14" viewBox="0 0 26 14"><rect x=".5" y=".5" width="22" height="13" rx="3" fill="none" stroke="#cffafe"/><rect x="2.5" y="2.5" width="${18 * pct / 100}" height="9" rx="1.5" fill="#2dd4bf"/><rect x="23" y="4.5" width="2.5" height="5" rx="1" fill="#cffafe"/></svg>${pct}%</span><span>БГ</span><span class="clock">14:32<br>07.12.2026</span></div>`;
const taskbar = (extra = '') => `<div class="bar"><div class="z">Z</div><div class="ic on" style="background:#f59e0b33">📁</div><div class="ic" style="background:#f9731633">🦊</div><div class="ic" style="background:#3b82f633">📄</div><div class="ic" style="background:#10b98133">🎵</div><div class="ic" style="background:#64748b33">⚙️</div>${tray()}${extra}</div>`;

const PAGES = {
  desktop: `<div class="wall"></div>
  <div style="position:absolute;left:24px;top:22px;width:110px;text-align:center;font-size:13px;text-shadow:0 1px 3px #000"><div class="z" style="width:52px;height:52px;margin:0 auto 6px;font-size:26px">Z</div>Инсталирай<br>Zenys Lyptto</div>
  <div class="glass" style="position:absolute;right:16px;bottom:62px;width:380px;padding:20px">
    <div style="display:flex;align-items:center;gap:14px"><svg width="54" height="28" viewBox="0 0 26 14"><rect x=".5" y=".5" width="22" height="13" rx="3" fill="none" stroke="#cffafe"/><rect x="2.5" y="2.5" width="14" height="9" rx="1.5" fill="#2dd4bf"/><rect x="23" y="4.5" width="2.5" height="5" rx="1" fill="#cffafe"/></svg>
      <div><div style="font-size:26px;font-weight:800">78%</div><div style="color:#99f6e4;font-size:14px">Остават около 5 ч 40 мин</div></div></div>
    <div style="margin:18px 0 8px;font-size:13px;color:#a5b4fc;font-weight:700;letter-spacing:.04em">РЕЖИМ НА ЗАХРАНВАНЕ</div>
    <div style="display:grid;grid-template-columns:repeat(3,1fr);gap:6px;font-size:13px;text-align:center">
      <div style="padding:10px 4px;border-radius:10px;background:#14b8a6;color:#042f2e;font-weight:800">🍃 Пестене</div><div style="padding:10px 4px;border-radius:10px;background:rgba(255,255,255,.07)">⚖️ Баланс</div><div style="padding:10px 4px;border-radius:10px;background:rgba(255,255,255,.07)">🚀 Мощност</div></div>
    <div style="display:flex;justify-content:space-between;align-items:center;margin-top:16px;padding:12px 14px;border-radius:12px;background:rgba(255,255,255,.06)"><div><b style="font-size:14px">Пази батерията</b><div style="font-size:12.5px;color:#cbd5e1">Зарежда до 80%, за да издържи повече години</div></div><div style="width:44px;height:24px;border-radius:99px;background:#14b8a6;position:relative"><i style="position:absolute;right:3px;top:3px;width:18px;height:18px;border-radius:50%;background:#fff"></i></div></div>
    <div style="display:flex;justify-content:space-between;margin-top:12px;font-size:13px;color:#cbd5e1"><span>☀️ Яркост</span><span style="flex:1;margin:8px 12px;height:5px;border-radius:9px;background:linear-gradient(90deg,#2dd4bf 60%,rgba(255,255,255,.15) 60%)"></span><span>60%</span></div>
  </div>
  ${taskbar()}`,

  splash: `<div class="wall"></div><div style="position:absolute;inset:0;background:radial-gradient(circle at 50% 45%,rgba(10,16,48,.1),rgba(5,10,30,.55))"></div>
  <div style="position:absolute;left:0;right:0;top:180px;text-align:center">
    <div style="filter:drop-shadow(0 18px 30px rgba(0,0,0,.45))">${LUPI('hi', 210)}</div>
    <div style="font-size:120px;font-weight:900;letter-spacing:-2px;margin-top:-10px;text-shadow:0 10px 40px rgba(0,0,0,.5)">Zenys</div>
    <div style="font-size:30px;color:#99f6e4;font-weight:600;margin-top:4px">Добре дошли</div>
    <div style="display:flex;gap:12px;justify-content:center;margin-top:90px">${[0, 1, 2, 3, 4].map(i => `<i style="width:9px;height:9px;border-radius:50%;background:${i === 1 ? '#2dd4bf' : 'rgba(255,255,255,.35)'}"></i>`).join('')}</div>
  </div>`,

  login: `<div class="wall" style="filter:blur(2px);transform:scale(1.02)"></div><div style="position:absolute;inset:0;background:rgba(5,10,30,.25)"></div>
  <div style="position:absolute;left:0;right:0;top:110px;text-align:center">
    <div style="font-size:120px;font-weight:800;letter-spacing:-2px;line-height:1">14:32</div>
    <div style="font-size:26px;color:#e0f2fe;margin-top:8px">понеделник, 7 декември</div>
    <div style="width:132px;height:132px;border-radius:50%;margin:56px auto 12px;border:3px solid rgba(255,255,255,.75);background:radial-gradient(circle at 50% 40%,#134e4a,#0a1030);display:grid;place-items:center;overflow:hidden">${LUPI('happy', 118)}</div>
    <div style="font-size:26px;font-weight:800">Мария</div>
    <div style="display:flex;gap:10px;justify-content:center;margin-top:18px"><div style="width:300px;height:44px;border-radius:22px;background:rgba(255,255,255,.16);border:1px solid rgba(255,255,255,.35);text-align:left;padding:11px 18px;color:#e2e8f0;font-size:16px">Парола</div><div style="width:44px;height:44px;border-radius:50%;background:linear-gradient(135deg,#2dd4bf,#6366f1);display:grid;place-items:center;font-size:20px">➜</div></div>
    <div style="margin-top:18px;font-size:16px;color:#ccfbf1;display:inline-flex;gap:10px;align-items:center;padding:8px 16px;border-radius:99px;background:rgba(20,184,166,.18);border:1px solid rgba(45,212,191,.4)"><span style="font-size:22px">☝️</span>или докосни четеца за пръстов отпечатък</div>
  </div>
  <div style="position:absolute;left:24px;bottom:22px;font-size:15px;color:#e2e8f0">Zenys Lyptto · БГ</div>
  <div style="position:absolute;right:24px;bottom:22px;font-size:15px;color:#e2e8f0;display:flex;gap:22px"><span>🔋 78%</span><span>⏻ Изключване</span><span>⟳ Рестарт</span></div>`,

  touchpad: `<div class="wall"></div>
  <div class="glass" style="position:absolute;left:250px;top:120px;width:1100px;height:560px;display:flex;overflow:hidden">
    <div style="width:250px;background:rgba(255,255,255,.04);padding:18px 12px;font-size:14.5px;color:#cbd5e1;display:flex;flex-direction:column;gap:4px">
      <div style="padding:9px 12px;border-radius:9px;background:rgba(255,255,255,.08);margin-bottom:8px">🔎 Търсене…</div>
      ${['🖱️ Мишка', '👆 Тъчпад и жестове', '⌨️ Клавиатура', '🔋 Захранване', '🖥️ Екран', '🔒 Пръстов отпечатък', '📶 Wi-Fi', '🎧 Bluetooth'].map((t, i) => `<div style="padding:9px 12px;border-radius:9px;${i === 1 ? 'background:#14b8a6;color:#042f2e;font-weight:800' : ''}">${t}</div>`).join('')}
    </div>
    <div style="flex:1;padding:26px 30px">
      <div style="font-size:26px;font-weight:800">Тъчпад и жестове</div>
      <div style="color:#99f6e4;margin-top:4px">Готово за работа още при първото включване</div>
      <div style="display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-top:22px">
        ${[['Докосване = щракване', 'Леко докосни, вместо да натискаш'], ['Естествено превъртане', 'Като на телефон'], ['Без случайни докосвания', 'Изключва се, докато пишеш'], ['Десен бутон с два пръста', 'Докосни с два пръста']].map(x => `<div style="display:flex;justify-content:space-between;align-items:center;padding:14px 16px;border-radius:12px;background:rgba(255,255,255,.06)"><div><b>${x[0]}</b><div style="font-size:13px;color:#cbd5e1">${x[1]}</div></div><div style="width:44px;height:24px;border-radius:99px;background:#14b8a6;position:relative;flex:none"><i style="position:absolute;right:3px;top:3px;width:18px;height:18px;border-radius:50%;background:#fff"></i></div></div>`).join('')}
      </div>
      <div style="margin-top:24px;font-size:13px;color:#a5b4fc;font-weight:700;letter-spacing:.04em">ЖЕСТОВЕ</div>
      <div style="display:grid;grid-template-columns:repeat(3,1fr);gap:12px;margin-top:10px">
        ${[['3 пръста ↑', 'Всички прозорци'], ['3 пръста ↓', 'Работният плот'], ['4 пръста ← →', 'Друг работен плот']].map(x => `<div style="padding:18px;border-radius:14px;background:linear-gradient(160deg,rgba(45,212,191,.18),rgba(99,102,241,.14));border:1px solid rgba(45,212,191,.3);text-align:center"><div style="height:90px;border-radius:12px;border:2px solid rgba(255,255,255,.45);display:grid;place-items:center;font-size:26px;font-weight:800;margin-bottom:12px">${x[0]}</div><b>${x[1]}</b></div>`).join('')}
      </div>
    </div>
  </div>
  ${taskbar()}`,

  wallpapers: `<div style="position:absolute;inset:0;background:#0b1233;padding:40px 48px">
    <div style="font-size:40px;font-weight:800;color:#99f6e4">Zenys Lyptto · „Бриз“</div>
    <div style="display:grid;grid-template-columns:1fr 1fr;gap:28px 30px;margin-top:30px">
      ${[['Бриз · основен', ''], ['Нощен бриз', 'filter:brightness(.62) saturate(1.1)'], ['Лагуна', 'filter:hue-rotate(-28deg) saturate(1.2) brightness(1.08)'], ['Лавандула', 'filter:hue-rotate(55deg) saturate(1.1)']].map(x => `<div><div style="height:318px;border-radius:6px;background:url(${WALL}) center/cover;${x[1]}"></div><div style="margin-top:10px;font-size:22px;font-weight:600;color:#e2e8f0">${x[0]}</div></div>`).join('')}
    </div></div>`,

  lupi: `<div style="position:absolute;inset:0;background:radial-gradient(circle at 50% 0%,#134e4a,#0b1233 65%);padding:44px 48px">
    <div style="font-size:44px;font-weight:900;color:#fff">Запознай се с <span style="color:#5eead4">Лупи</span></div>
    <div style="font-size:21px;color:#ccfbf1;margin-top:6px">Талисманът на Zenys Lyptto: малко лаптопче с листенце, което пести батерията</div>
    <div style="display:grid;grid-template-columns:repeat(4,1fr);gap:24px;margin-top:90px">
      ${[['hi', 'Здрасти!', 'Посреща те при стартиране'], ['happy', 'Щастлив', 'Всичко работи, батерията е добре'], ['charge', 'Зарежда', 'Включен е в контакта'], ['sleep', 'Спи', 'Капакът е затворен - заспива']].map(x => `<div style="text-align:center;padding:40px 10px 44px;border-radius:22px;background:rgba(255,255,255,.05);border:1px solid rgba(45,212,191,.25)">${LUPI(x[0], 300)}<div style="font-size:28px;font-weight:800;margin-top:10px">${x[1]}</div><div style="font-size:17px;color:#99f6e4;margin-top:6px">${x[2]}</div></div>`).join('')}
    </div></div>`,
};

(async () => {
  fs.mkdirSync(OUT, { recursive: true });
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 1600, height: 900 } });
  for (const [name, html] of Object.entries(PAGES)) {
    await p.setContent(`<!doctype html><meta charset="utf-8"><style>${CSS}</style><body>${html}</body>`);
    await p.waitForTimeout(300);
    const big = path.join(OUT, name + '.jpg');
    await p.screenshot({ path: big, type: 'jpeg', quality: 88 });
    console.log(big);
  }
  await b.close();
})();
