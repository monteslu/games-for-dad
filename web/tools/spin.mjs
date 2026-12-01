// DOES THE CURVE ACTUALLY CURVE? Throw the same shot three times -- full
// left spin, straight, full right spin -- and compare where the ball ends
// up. The spin meter sweeps, so the tap timing decides the value; tapping
// at different points in the sweep gives different curves.
//
// Compares the FINAL frames: if the curve matters, the ball finishes in
// visibly different places and the pins fall differently.
import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
const vite=spawn('npx',['vite','--port','5199','--strictPort'],{cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));
const b=await chromium.launch({headless:true,args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
const sample=()=>{const c=document.querySelector('canvas.screen');
 const o=document.createElement('canvas'); o.width=c.width; o.height=c.height;
 const x=o.getContext('2d',{willReadFrequently:true}); x.drawImage(c,0,0);
 const d=x.getImageData(0,0,c.width,c.height).data;const s=[];
 for(let i=0;i<d.length;i+=4)s.push((d[i]<<16)|(d[i+1]<<8)|d[i+2]);return s;};
const diff=(a,c)=>{let n=0;for(let i=0;i<a.length;i++) if(a[i]!==c[i])n++;return n;};

// Tap at three different moments in the sweep -> three different curves.
const shots={};
for (const [name,wait] of [['early',150],['mid',560],['late',980]]) {
  const pg=await b.newPage({viewport:{width:1280,height:800},hasTouch:true});
  await pg.goto('http://127.0.0.1:5199/#/play/bowling');
  await pg.click('#start');
  await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
  await pg.waitForTimeout(3500);
  const box=await pg.locator('canvas.screen').boundingBox();
  const x0=box.x+box.width*0.42, y0=box.y+box.height*0.58;
  // identical straight pull every time, so ONLY the curve differs
  await pg.mouse.move(x0,y0); await pg.mouse.down();
  for(let i=1;i<=12;i++){ await pg.mouse.move(x0-i*16, y0); await pg.waitForTimeout(30); }
  await pg.mouse.up(); await pg.waitForTimeout(700);
  // let the marker travel, then tap
  await pg.waitForTimeout(wait);
  const mx=box.x+box.width*0.5, my=box.y+box.height*0.80;
  await pg.mouse.move(mx,my); await pg.mouse.down(); await pg.waitForTimeout(150); await pg.mouse.up();
  await pg.waitForTimeout(5000);   // let the ball run the whole lane
  shots[name]=await pg.evaluate(sample);
  await pg.screenshot({path:`/home/monteslu/code/cliemu/games-for-dad/web/play-shots/spin-${name}.png`});
  await pg.close();
}
const em=diff(shots.early,shots.mid), ml=diff(shots.mid,shots.late), el=diff(shots.early,shots.late);
console.log(`  early vs mid:  ${em} px`);
console.log(`  mid vs late:   ${ml} px`);
console.log(`  early vs late: ${el} px`);
const ok = el > 2000;
console.log(ok?'  CURVE HAS IMPACT: different spins finish differently':'  *** curve barely changes the shot ***');
await b.close(); vite.kill('SIGTERM'); process.exit(ok?0:1);
