// DOES AIMING ACTUALLY AIM? Pull back at three different angles and assert
// the resulting frames DIFFER FROM EACH OTHER. A game where the aim line
// barely moves passes any "did the screen change" test, because the power
// arrow changes too -- so this compares aim against aim.
import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
const vite=spawn('npx',['vite','--port','5196','--strictPort'],{cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));
const b=await chromium.launch({headless:true,args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
const pg=await b.newPage({viewport:{width:1280,height:800},hasTouch:true});
await pg.goto('http://127.0.0.1:5196/#/play/bowling');
await pg.click('#start');
await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
await pg.waitForTimeout(3500);
const box=await pg.locator('canvas.screen').boundingBox();
// Sample only the LANE band, so the reading is about the aim line and not
// the scoreboard or the meter.
// FULL RESOLUTION over the lane band. The aim line is one or two pixels
// thick; downsampling to a 64x20 grid averaged it clean away, so three
// visibly different lines all sampled identical and the test reported
// "aim does not move" about a game whose aim was working. Read the strip
// at native size and count how many pixels differ.
const sample=()=>{const c=document.querySelector('canvas.screen');
 const y0=Math.floor(c.height*0.34), h=Math.floor(c.height*0.10);
 const o=document.createElement('canvas'); o.width=c.width; o.height=h;
 const x=o.getContext('2d',{willReadFrequently:true});
 x.drawImage(c, 0, y0, c.width, h, 0, 0, c.width, h);
 const d=x.getImageData(0,0,c.width,h).data;const s=[];
 for(let i=0;i<d.length;i+=4)s.push((d[i]<<16)|(d[i+1]<<8)|d[i+2]);return s;};
const diff=(a,c)=>{let n=0;for(let i=0;i<a.length;i++) if(a[i]!==c[i])n++;return n;};

const x0=box.x+box.width*0.42, y0=box.y+box.height*0.58;
const shots={};
for (const [name,sy] of [['up',-9],['straight',0],['down',9]]) {
  await pg.mouse.move(x0,y0);
  await pg.mouse.down();
  for(let i=1;i<=12;i++){ await pg.mouse.move(x0-i*16, y0+i*sy); await pg.waitForTimeout(30); }
  await pg.waitForTimeout(300);
  shots[name]=await pg.evaluate(sample);
  await pg.screenshot({path:`/home/monteslu/code/cliemu/games-for-dad/web/play-shots/aim-${name}.png`});
  // abandon this pull without throwing: drag forward past the ball (power 0)
  for(let i=12;i>=0;i--){ await pg.mouse.move(x0-i*16, y0+i*sy); await pg.waitForTimeout(12); }
  await pg.mouse.move(x0+40, y0);
  await pg.mouse.up();
  await pg.waitForTimeout(500);
}
const a=diff(shots.up,shots.straight), c=diff(shots.straight,shots.down), ac=diff(shots.up,shots.down);
console.log(`  up vs straight: ${a} px`);
console.log(`  straight vs down: ${c} px`);
console.log(`  up vs down:      ${ac} px`);
const ok = a>50 && c>50 && ac>100;
console.log(ok?'  AIM WORKS: three pulls give three different lines':'  *** AIM DOES NOT MOVE THE LINE ***');
await b.close(); vite.kill('SIGTERM'); process.exit(ok?0:1);
