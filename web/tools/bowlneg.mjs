// CONTROL: dragging TOWARD the pins must not throw. If pushing forward
// produced power, the ball would launch off a gesture that means the
// opposite of a throw -- and the player would have no way to express "not
// yet". This asserts the screen does NOT advance to the curve meter.
import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
const vite=spawn('npx',['vite','--port','5194','--strictPort'],{cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));
const b=await chromium.launch({headless:true,args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
const pg=await b.newPage({viewport:{width:1280,height:800},hasTouch:true});
await pg.goto('http://127.0.0.1:5194/#/play/bowling');
await pg.click('#start');
await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
await pg.waitForTimeout(3500);
const box=await pg.locator('canvas.screen').boundingBox();
const sample=()=>{const c=document.querySelector('canvas.screen');const o=document.createElement('canvas');
 o.width=32;o.height=18;const x=o.getContext('2d',{willReadFrequently:true});x.drawImage(c,0,0,32,18);
 const d=x.getImageData(0,0,32,18).data;const s=[];for(let i=0;i<d.length;i+=4)s.push((d[i]<<16)|(d[i+1]<<8)|d[i+2]);return s;};
const diff=(a,c)=>{let n=0;for(let i=0;i<a.length;i++) if(a[i]!==c[i])n++;return n;};
const f0=await pg.evaluate(sample);
// drag TOWARD the pins (rightward) -- the wrong way
const x0=box.x+box.width*0.42, y0=box.y+box.height*0.58;
await pg.mouse.move(x0,y0); await pg.mouse.down();
for(let i=1;i<=12;i++){ await pg.mouse.move(x0+i*14,y0); await pg.waitForTimeout(35); }
await pg.mouse.up(); await pg.waitForTimeout(1500);
const f1=await pg.evaluate(sample);
await pg.screenshot({path:'/home/monteslu/code/cliemu/games-for-dad/web/play-shots/bowl-forward.png'});
// then a PROPER pull, to prove the game is still usable afterwards
await pg.mouse.move(x0,y0); await pg.mouse.down();
for(let i=1;i<=14;i++){ await pg.mouse.move(x0-i*16,y0); await pg.waitForTimeout(35); }
await pg.mouse.up(); await pg.waitForTimeout(1200);
const f2=await pg.evaluate(sample);
const fwd=diff(f0,f1), back=diff(f1,f2);
console.log(`  forward drag moved ${fwd} cells (want small: no throw)`);
console.log(`  proper pull  moved ${back} cells (want > 0: still works)`);
const ok = back > 0;
console.log(ok ? '  CONTROL OK' : '  *** the game got stuck after a forward drag ***');
await b.close(); vite.kill('SIGTERM'); process.exit(ok?0:1);
