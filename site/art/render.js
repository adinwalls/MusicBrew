// Renders every scene in scenes.html to ../media/concept-<scene>-<dark|light>.jpg
// Usage (from the site/art folder): node render.js
const { chromium } = require('playwright');
const path = require('path');
(async () => {
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 1320, height: 900 }, deviceScaleFactor: 1 });
  await p.goto('file://' + path.resolve(__dirname, 'scenes.html'));
  await p.evaluate(() => document.fonts.ready);
  const ids = await p.$$eval('.scene', els => els.map(e => e.id));
  for (const mode of ['dark', 'light']) {
    await p.evaluate(m => { if (m === 'light') document.documentElement.dataset.mb = 'light'; else delete document.documentElement.dataset.mb; }, mode);
    for (const id of ids) {
      await (await p.$('#' + id)).screenshot({ path: path.resolve(__dirname, '../media', `concept-${id}-${mode}.jpg`), type: 'jpeg', quality: 82 });
    }
  }
  await b.close();
  console.log('rendered', ids.length * 2);
})();
