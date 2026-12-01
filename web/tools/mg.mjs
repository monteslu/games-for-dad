import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
const vite=spawn('npx',['vite','--port','5195','--strictPort'],{cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));
const b=await chromium.launch({headless:true,args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
const pg=await b.newPage({viewport:{width:1280,height:800},hasTouch:true});
await pg.goto('http://127.0.0.1:5195/#/play/minigolf');
await pg.click('#start');
await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
await pg.waitForTimeout(4000);
const box=await pg.locator('canvas.screen').boundingBox();
const sample=()=>{const c=document.querySelector('canvas.screen');const o=document.createElement('canvas');
 o.width=32;o.height=18;const x=o.getContext('2d',{willReadFrequently:true});x.drawImage(c,0,0,32,18);
 const d=x.getImageData(0,0,32,18).data;const s=[];for(let i=0;i<d.length;i+=4)s.push((d[i]<<16)|(d[i+1]<<8)|d[i+2]);return s;};
const diff=(a,c)=>{let n=0;for(let i=0;i<a.length;i++) if(a[i]!==c[i])n++;return n;};
const f0=await pg.evaluate(sample);
// a drag, the way it is played
const x0=box.x+box.width*0.5, y0=box.y+box.height*0.5;
await pg.mouse.move(x0,y0); await pg.mouse.down();
for(let i=1;i<=14;i++){ await pg.mouse.move(x0, y0+i*10); await pg.waitForTimeout(35); }
await pg.waitForTimeout(300);
const f1=await pg.evaluate(sample);
await pg.screenshot({path:'/home/monteslu/code/cliemu/games-for-dad/web/play-shots/mg-pull.png'});
await pg.mouse.up(); await pg.waitForTimeout(3000);
const f2=await pg.evaluate(sample);
await pg.screenshot({path:'/home/monteslu/code/cliemu/games-for-dad/web/play-shots/mg-struck.png'});
console.log(`  pulling moved ${diff(f0,f1)} cells; after release ${diff(f1,f2)} cells`);
await b.close(); vite.kill('SIGTERM'); process.exit(0);
