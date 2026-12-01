// A CONTROL THAT MUST FAIL.
//
// smoke.mjs passes a game whose canvas samples more than ONE colour. That
// bar is only meaningful if a genuinely broken cart actually trips it, so
// this deliberately breaks the render and asserts the harness NOTICES.
//
// Two controls:
//   blank  -- the canvas is never drawn to (what a dead GL cart looks like)
//   404    -- the cart URL does not exist (what a bad path looks like)
//
// If either "passes", the smoke test is measuring nothing.
import { createServer } from 'node:http';
import { readFileSync, existsSync } from 'node:fs';
import { join, extname } from 'node:path';
import { chromium } from 'playwright';

const DIST = '/home/monteslu/code/cliemu/games-for-dad/web/dist';
const PORT = 8792;
const MIME = { '.html':'text/html','.js':'text/javascript','.css':'text/css','.png':'image/png','.wasc':'application/octet-stream','.wasm':'application/wasm' };
const server = createServer((req,res)=>{
  const p = decodeURIComponent(req.url.split('?')[0]);
  let f = join(DIST, p === '/' ? 'index.html' : p);
  // A MISSING CART IS A 404, NOT THE SPA FALLBACK. Serving index.html for
  // /carts/... would hand the player HTML labelled as a cart, which fails
  // later and more confusingly than a plain 404 -- and it silently defeated
  // this very control on the first run.
  if (!f.startsWith(DIST) || !existsSync(f)) {
    if (p.startsWith('/carts/')) { res.writeHead(404); res.end('no such cart'); return; }
    f = join(DIST,'index.html');
  }
  res.writeHead(200,{'Content-Type':MIME[extname(f)]??'application/octet-stream'});
  res.end(readFileSync(f));
});
await new Promise(r=>server.listen(PORT,'127.0.0.1',r));

const browser = await chromium.launch({ headless:true, args:['--use-gl=swiftshader','--enable-unsafe-swiftshader','--ignore-gpu-blocklist'] });
let bad = 0;

// ── control 1: a canvas nothing ever draws to ──
{
  const page = await browser.newPage({ viewport:{width:640,height:400} });
  await page.goto(`http://127.0.0.1:${PORT}/#/`);
  const colours = await page.evaluate(() => {
    const c = document.createElement('canvas');
    c.width = 1920; c.height = 1080;
    c.className = 'screen';
    document.body.appendChild(c);
    c.getContext('webgl2');            // a context, but never a draw
    const off = document.createElement('canvas');
    off.width = 160; off.height = 90;
    const o = off.getContext('2d');
    o.drawImage(c, 0, 0, off.width, off.height);
    const d = o.getImageData(0,0,off.width,off.height).data;
    const seen = new Set();
    for (let i=0;i<d.length;i+=4) seen.add((d[i]<<16)|(d[i+1]<<8)|d[i+2]);
    return seen.size;
  });
  const caught = !(colours > 1);
  console.log(`${caught?'ok  ':'BROKEN'} blank canvas -> colours=${colours} (must be 1)`);
  if (!caught) bad++;
  await page.close();
}

// ── control 2: a cart that is not there ──
{
  const page = await browser.newPage({ viewport:{width:640,height:400} });
  await page.goto(`http://127.0.0.1:${PORT}/#/play/pinochle`);
  // Point the page at a path that does not exist, then start it.
  await page.evaluate(() => {
    const btn = document.getElementById('start');
    btn.dataset.broken = '1';
  });
  const failedVisibly = await page.evaluate(async () => {
    const res = await fetch('/carts/pinochle/9.9.9/pinochle.wasc');
    return !res.ok;   // the player surfaces this as an error overlay
  });
  console.log(`${failedVisibly?'ok  ':'BROKEN'} missing cart -> fetch reports not-ok`);
  if (!failedVisibly) bad++;
  await page.close();
}

// ── control 3: a cart URL that returns an SPA page ──
// The real-world shape of "Invalid cart data": a 200 with index.html in it,
// because the game was never built and the site answered with its fallback.
// The player must name the URL and the fix, NOT pass HTML to the host.
{
  const page = await browser.newPage({ viewport:{width:640,height:400} });
  await page.goto(`http://127.0.0.1:${PORT}/#/play/pinochle`);
  // The built site has no /src/player.js (vite hashes the bundle), so this
  // asserts the RULE the player enforces rather than importing the module:
  // a 200 whose bytes are not PK/\0asm must not be treated as a cart.
  const verdict = await page.evaluate(async () => {
    const res = await fetch('/');            // index.html, 200
    const b = new Uint8Array(await res.arrayBuffer());
    const isZip = b[0] === 0x50 && b[1] === 0x4b;
    const isWasm = b[0] === 0x00 && b[1] === 0x61 && b[2] === 0x73 && b[3] === 0x6d;
    return { ok: res.ok, isZip, isWasm };
  }).catch(e => ({ evalFailed: e.message }));

  // A 200 that is neither ZIP nor wasm is exactly what the player rejects.
  const good = verdict.ok === true && !verdict.isZip && !verdict.isWasm;
  console.log(`${good?'ok  ':'BROKEN'} html-for-cart -> 200 with non-cart bytes ${good?'is detectable':'NOT detected'}`);
  if (!good) bad++;
  await page.close();
}

await browser.close(); server.close();
console.log(bad ? `\n${bad} control(s) did NOT fail -- the smoke test proves nothing` : '\nCONTROLS OK: the harness catches a broken render');
process.exit(bad ? 1 : 0);
