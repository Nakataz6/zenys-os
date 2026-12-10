// Рисува иконките на програмите (PNG) от SVG символите в design/desktop.html.
// Пуска се рядко, само при промяна на иконките:  node tools/render_icons.js
const { chromium } = require('playwright');
const fs = require('fs'), path = require('path');
const root = path.join(__dirname, '..');
const html = fs.readFileSync(path.join(root, 'design/desktop.html'), 'utf8');
const defs = html.match(/<svg style="display:none">[\s\S]*?<\/svg>/)[0];
const ICONS = [ // име, символ, градиент
  ['files','folder','#4d8dff,#2459d6'], ['browser','globe','#ffb35c,#e5702a'], ['terminal','term','#2b3550,#141a2c'],
  ['notes','note','#8e9bb8,#56627e'],   ['store','bag','#a77bff,#6a3fe0'],     ['photos','img','#5ad1c5,#1f8f9e'],
  ['music','music','#ff7aa2,#d63c6b'],  ['video','video','#f3c75c,#d1931f'],   ['calc','calc','#8e9bb8,#56627e'],
  ['monitor','chart','#61d68a,#22985a'],['zeni','chat','#4d8dff,#2459d6'],     ['settings','gear','#2b3550,#141a2c'],
  ['bell','bell','#5ad1c5,#1f8f9e'],
  ['clock','clock','#5b97ff,#6a3fe0'], ['paint','brush','#ff9a5c,#e5484d'], ['snake','game','#61d68a,#1f8f9e'], ['install','down','#f39a3c,#e5484d'],
];
const GLYPHS = ['search','term','folder','back','wifi','vol','bat','power','lock','home','note','img','music','video','down','trash','drive'];
(async () => {
  const b = await chromium.launch(); const p = await b.newPage();
  for (const size of [52, 38, 26]) for (const [name, sym, g] of ICONS) {
    const r = Math.round(size * 0.29), s = Math.round(size * 0.5);
    await p.setContent(`<html><body style="margin:0;background:transparent">${defs}
      <div id=t style="width:${size}px;height:${size}px;border-radius:${r}px;display:grid;place-items:center;color:#fff;
      background:linear-gradient(145deg,${g});box-shadow:inset 0 1px 0 rgba(255,255,255,.25)">
      <svg style="width:${s}px;height:${s}px;stroke:currentColor;fill:none;stroke-width:2;stroke-linecap:round;stroke-linejoin:round"><use href="#${sym}"/></svg></div></body></html>`);
    await (await p.$('#t')).screenshot({ path: path.join(root, `assets/icons/${name}-${size}.png`), omitBackground: true });
  }
  for (const sym of GLYPHS) {   // малки бели символи (лента, странично меню)
    await p.setContent(`<html><body style="margin:0;background:transparent">${defs}
      <svg id=t style="width:20px;height:20px;stroke:#fff;fill:none;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round"><use href="#${sym}"/></svg></body></html>`);
    await (await p.$('#t')).screenshot({ path: path.join(root, `assets/icons/g-${sym}.png`), omitBackground: true });
  }
  await b.close();
})();
