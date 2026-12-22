// Draws an HTML page to a PNG with headless Chromium (Playwright): node shoot.js IN.html OUT.png [width] [scale]
const { chromium } = require('playwright');
(async () => {
  const [inp, out, width = '1800', scale = '1'] = process.argv.slice(2);
  const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--allow-file-access-from-files'] });
  const page = await browser.newPage({ viewport: { width: +width, height: 900 }, deviceScaleFactor: +scale });
  page.on('console', m => { if (m.type() === 'error') console.error(m.text()); });
  await page.goto('file://' + require('path').resolve(inp));
  try { await page.waitForFunction('window.DONE === true || !document.querySelector("script[type=module]")', null, { timeout: 120000 }); } catch (e) { console.error('timed out'); }
  await page.screenshot({ path: out, fullPage: true });
  await browser.close();
})();
