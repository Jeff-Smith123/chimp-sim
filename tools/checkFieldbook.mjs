// Offline integration check for tools/fieldbook.py. Run from the project root.
import { chromium } from 'playwright';
import { pathToFileURL } from 'node:url';
import path from 'node:path';
import assert from 'node:assert/strict';

const dir = path.resolve('build/RiverStudy/Showcase');
const url = name => pathToFileURL(path.join(dir,name)).href;
const errors = [];
const browser = await chromium.launch({headless:true}).catch(() =>
  chromium.launch({headless:true,channel:'chrome'}));
try {
  const page = await browser.newPage({viewport:{width:1440,height:941},offline:true});
  page.on('pageerror', e => errors.push(e.message));
  page.on('requestfailed', r => { if (!r.failure().errorText.includes('ABORTED')) errors.push(r.url()); });
  const snap = name => page.screenshot({path:path.join(dir,name+'.jpg'), quality:90});
  const pair = () => page.locator('#pair img').evaluateAll(images=>Promise.all(images.map(im=>im.decode())));
  await page.goto(url('index.html'));
  await pair();
  await snap('Desktop');
  const visibleLabel = await page.locator('#views [aria-pressed=true]').evaluate(b=>{
    const style=getComputedStyle(b);
    return style.color!==style.backgroundColor;
  });
  assert.ok(visibleLabel,'The active camera must be legible');
  const cameras = page.locator('#views button');
  const passes = page.locator('#steps button');
  assert.ok(await passes.count()>=7);
  assert.equal(await cameras.count(),8);
  for (const view of await cameras.all()) {
    await view.click();
    for(const step of await passes.all()){
      await step.click();
      await pair();
      assert.equal(await step.getAttribute('aria-pressed'),'true');
    }
  }
  await page.locator('#swap').click();
  await pair();
  assert.ok((await page.locator('#lefttitle').textContent()).includes('01 /'));
  await page.keyboard.press('ArrowRight');
  await pair();
  assert.equal(await page.locator('#left').getAttribute('src'),await page.locator('#right').getAttribute('src'));
  await page.keyboard.press('ArrowLeft');
  await page.locator('#swap').click();
  await cameras.first().click();
  await pair();
  await page.locator('img').evaluateAll(images => Promise.all(images.map(im=>im.decode())));
  const checkWidth=async()=>assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
  await checkWidth();
  await page.setViewportSize({width:390,height:844});
  await checkWidth();
  await page.evaluate(()=>scrollTo(0,0));
  await snap('Phone');
  await page.locator('header a').click();
  for (const mobile of [true,false]) {
    if (!mobile) {
      await page.setViewportSize({width:1440,height:941});
      await page.reload();
    }
    await page.waitForSelector('#pair button:enabled');
    await pair();
    await checkWidth();
    await snap(mobile?'PhonePair':'FirstLook');
    const photo = page.locator('#pair button:has(img[src*="KibaleWalk"])');
    const game = page.locator('#pair button:has(img[src*="Patch"])');
    await (mobile?photo:game).click();
    assert.ok(await page.locator('#round').isVisible());
    assert.ok((await photo.textContent()).includes('Kibale'));
    assert.ok((await game.textContent()).includes('Primal'));
    assert.ok((await page.locator('#result').textContent()).includes(mobile?'photograph':'game'));
  }
  assert.deepEqual(errors,[]);
  console.log('All views and passes load. Desktop and phone layouts, comparison and answer reveal passed.');
} finally {await browser.close();}
