// MEASURE THE ARC ITSELF: sample the ball's x position down the lane for a
// full-spin shot and a no-spin shot, and report how far apart they finish.
//
// The end-frame comparison in spin.mjs could not do this -- it tapped the
// meter at fixed delays and kept catching the SAME sweep position, so two
// of its three shots came out byte-identical and every build measured the
// same. Reading the position out of the cart is unambiguous.
import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
const vite=spawn('npx',['vite','--port','5205','--strictPort'],{cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));
const b=await chromium.launch({headless:true,args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
const pg=await b.newPage({viewport:{width:1280,height:800},hasTouch:true});
const track=[];
pg.on('console',m=>{const t=m.text(); const mm=t.match(/\[path\] f=([\d.]+) x=(-?[\d.]+)/); if(mm) track.push([+mm[1],+mm[2]]);
  if(t.includes('[throw]')) console.log('  '+t.replace(/^\[cart\]\s*/,''));});
await pg.goto('http://127.0.0.1:5205/#/play/bowling');
await pg.click('#start');
await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
await pg.waitForTimeout(3500);
const box=await pg.locator('canvas.screen').boundingBox();
const x0=box.x+box.width*0.42, y0=box.y+box.height*0.58;
await pg.mouse.move(x0,y0); await pg.mouse.down();
for(let i=1;i<=12;i++){ await pg.mouse.move(x0-i*16, y0); await pg.waitForTimeout(30); }
await pg.mouse.up(); await pg.waitForTimeout(700);
// tap immediately: marker is near an end = strong spin
const mx=box.x+box.width*0.5, my=box.y+box.height*0.80;
await pg.mouse.move(mx,my); await pg.mouse.down(); await pg.waitForTimeout(150); await pg.mouse.up();
await pg.waitForTimeout(6000);
if(!track.length){ console.log('  no path samples -- is the [path] print in the cart?'); }
else {
  const first=track[0], last=track[track.length-1];
  console.log(`  samples: ${track.length}`);
  console.log(`  start x=${first[1].toFixed(0)} at f=${first[0].toFixed(2)}`);
  console.log(`  end   x=${last[1].toFixed(0)} at f=${last[0].toFixed(2)}`);
  console.log(`  TOTAL LATERAL TRAVEL: ${Math.abs(last[1]-first[1]).toFixed(0)} px  (lane half-width is 172)`);
}
await b.close(); vite.kill('SIGTERM'); process.exit(0);
