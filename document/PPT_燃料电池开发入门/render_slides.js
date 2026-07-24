
const { chromium } = require('playwright');
const path = require('path');
const fs = require('fs');

(async () => {
  const outDir = 'E:/NTP012_mini/document/PPT_燃料电池开发入门';
  const htmlPath = path.join(outDir, 'index.html');
  const slidesDir = path.join(outDir, 'slides');
  fs.mkdirSync(slidesDir, { recursive: true });
  let browser;
  try {
    browser = await chromium.launch({ headless: true });
  } catch (err) {
    browser = await chromium.launch({ headless: true, channel: 'chrome' });
  }
  const page = await browser.newPage({ viewport: { width: 1600, height: 900 }, deviceScaleFactor: 1 });
  await page.goto('file:///' + htmlPath.replace(/\\/g, '/'), { waitUntil: 'networkidle' });
  await page.evaluate(async () => { await document.fonts.ready; });
  for (let i = 1; i <= 15; i += 1) {
    const id = '#s' + i;
    const p = path.join(slidesDir, `slide_${String(i).padStart(2, '0')}.png`);
    await page.locator(id).screenshot({ path: p });
  }
  await browser.close();
})();
