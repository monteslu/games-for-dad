// Every game, played hard, against the DEV SERVER. One browser, one vite.
// Reports GL errors per game with counts. This is the "does it survive real
// play" pass -- a 3-second load check misses anything that only fires once a
// match cascades, a shot resolves, or a hand is dealt.
import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
import { GAMES } from '../src/games.js';

const only = process.argv.find(a=>!a.startsWith('-') && GAMES.some(g=>g.id===a));
const games = only ? GAMES.filter(g=>g.id===only) : GAMES;

const vite = spawn('npx',['vite','--port','5190','--strictPort'],
  {cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));

const b = await chromium.launch({headless:true,
  args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
let bad = 0;
for (const g of games) {
  const pg = await b.newPage({viewport:{width:1280,height:800}, hasTouch:true});
  const errs = new Map();
  pg.on('console', m=>{ const t=m.text();
    if(/GL_INVALID|feedback|Uniform size|shader|link error/i.test(t)){
      errs.set(t.replace(/\[\.WebGL-[^\]]*\]\s*/,'').slice(0,110), (errs.get(t)||0)+1);
    }});
  pg.on('pageerror', e=>errs.set('THROW: '+e.message.slice(0,110),1));
  try {
    await pg.goto(`http://127.0.0.1:5190/#/play/${g.id}`);
    await pg.click('#start');
    await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
    await pg.waitForTimeout(2500);
    const box = await pg.locator('canvas.screen').boundingBox();
    for (let i=0;i<14;i++){
      for (const k of ['Comma','KeyD','KeyS','KeyA','KeyW']) {
        await pg.keyboard.down(k); await pg.waitForTimeout(70);
        await pg.keyboard.up(k);   await pg.waitForTimeout(90);
      }
      const x = box.x + box.width *(0.25+0.5*Math.abs(Math.sin(i)));
      const y = box.y + box.height*(0.25+0.5*Math.abs(Math.cos(i)));
      await pg.mouse.click(x,y);
      await pg.waitForTimeout(110);
    }
    await pg.waitForTimeout(2500);
    await pg.screenshot({path:`/home/monteslu/code/cliemu/games-for-dad/web/play-shots/long-${g.id}.png`}).catch(()=>{});
    if (errs.size) { bad++;
      console.log(`FAIL ${g.id.padEnd(15)}\n${[...errs].map(([k,v])=>'       '+k).join('\n')}`);
    } else console.log(`ok   ${g.id.padEnd(15)} no GL errors after full play`);
  } catch(e){ bad++; console.log(`FAIL ${g.id.padEnd(15)} ${e.message.split('\n')[0].slice(0,80)}`); }
  finally { await pg.close(); }
}
await b.close(); vite.kill('SIGTERM');
console.log(bad ? `\n${bad}/${games.length} games have GL errors under real play` : `\nALL ${games.length} CLEAN under real play`);
process.exit(bad?1:0);
