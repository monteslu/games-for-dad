// Read the AIM ANGLE ITSELF, not pixels. The cart packs its state into the
// debug channel; simpler and exact: drag at three angles and screenshot,
// then compare the aim-line region at full res with a FRESH page each time
// so no leftover drag state can carry between shots.
import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
const vite=spawn('npx',['vite','--port','5197','--strictPort'],{cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));
const b=await chromium.launch({headless:true,args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
// THE WHOLE CANVAS, AT FULL RESOLUTION. A cropped band and a downsampled
// grid both reported 0 differences between frames that are obviously
// different by eye -- the arrow and the aim line are thin and the crop kept
// missing them. Compare every pixel; there is no cleverness to get wrong.
const sample=()=>{const c=document.querySelector('canvas.screen');
 const o=document.createElement('canvas'); o.width=c.width; o.height=c.height;
 const x=o.getContext('2d',{willReadFrequently:true});
 x.drawImage(c,0,0);
 const d=x.getImageData(0,0,c.width,c.height).data;const s=[];
 for(let i=0;i<d.length;i+=4)s.push((d[i]<<16)|(d[i+1]<<8)|d[i+2]);return s;};
const shots={};
for (const [name,sy] of [['up',-11],['straight',0],['down',11]]) {
  const pg=await b.newPage({viewport:{width:1280,height:800},hasTouch:true});
  await pg.goto('http://127.0.0.1:5197/#/play/bowling');
  await pg.click('#start');
  await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
  await pg.waitForTimeout(3500);
  const box=await pg.locator('canvas.screen').boundingBox();
  const x0=box.x+box.width*0.42, y0=box.y+box.height*0.58;
  await pg.mouse.move(x0,y0); await pg.mouse.down();
  for(let i=1;i<=12;i++){ await pg.mouse.move(x0-i*16, y0+i*sy); await pg.waitForTimeout(30); }
  await pg.waitForTimeout(400);
  shots[name]=await pg.evaluate(sample);
  await pg.screenshot({path:`/home/monteslu/code/cliemu/games-for-dad/web/play-shots/aimv-${name}.png`});
  await pg.close();
}
const diff=(a,c)=>{let n=0;for(let i=0;i<a.length;i++) if(a[i]!==c[i])n++;return n;};
const a=diff(shots.up,shots.straight), c=diff(shots.straight,shots.down), ac=diff(shots.up,shots.down);
console.log(`  up vs straight: ${a} px`);
console.log(`  straight vs down: ${c} px`);
console.log(`  up vs down:      ${ac} px`);
const ok=a>50&&c>50&&ac>100;
console.log(ok?'  AIM WORKS':'  *** AIM DOES NOT MOVE ***');
await b.close(); vite.kill('SIGTERM'); process.exit(ok?0:1);
