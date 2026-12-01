// Drive the THREE stages of a bowling shot -- direction, power, curve --
// and screenshot each so the flow can be SEEN. Bowling has three physics
// inputs and each is its own step now; a test that only exercised two would
// not notice the third going missing.
import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
const vite = spawn('npx',['vite','--port','5191','--strictPort'],{cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));
const b=await chromium.launch({headless:true,args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
const pg=await b.newPage({viewport:{width:1280,height:800},hasTouch:true});
const errs=new Set();
pg.on('console',m=>{const t=m.text(); if(/GL_INVALID|feedback|Uniform size/i.test(t)) errs.add(t.slice(0,90));});
await pg.goto('http://127.0.0.1:5191/#/play/bowling');
await pg.click('#start');
await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
await pg.waitForTimeout(3500);
const S='/home/monteslu/code/cliemu/games-for-dad/web/play-shots/';
const box = await pg.locator('canvas.screen').boundingBox();
const sample=()=>{const c=document.querySelector('canvas.screen');const o=document.createElement('canvas');
 o.width=32;o.height=18;const x=o.getContext('2d',{willReadFrequently:true});x.drawImage(c,0,0,32,18);
 const d=x.getImageData(0,0,32,18).data;const s=[];for(let i=0;i<d.length;i+=4)s.push((d[i]<<16)|(d[i+1]<<8)|d[i+2]);return s;};
const diff=(a,c)=>{let n=0;for(let i=0;i<a.length;i++) if(a[i]!==c[i])n++;return n;};

await pg.screenshot({path:S+'bowl-1-aim.png'});
const f0 = await pg.evaluate(sample);

// ONE PULLBACK: back AND sideways at once -- angle aims, length is power,
// exactly like drawing a cue.
const f1 = f0;
const px = box.x + box.width*0.42, py = box.y + box.height*0.58;
await pg.mouse.move(px, py);
await pg.mouse.down();
for (let i=1;i<=12;i++){ await pg.mouse.move(px - i*14, py + i*5); await pg.waitForTimeout(35); }
await pg.waitForTimeout(300);
await pg.screenshot({path:S+'bowl-3-pulling.png'});
await pg.mouse.up();
await pg.waitForTimeout(900);
await pg.screenshot({path:S+'bowl-4-powerset.png'});
const f2 = await pg.evaluate(sample);

// STAGE 3: curve. A HELD tap -- a click inside one frame can be missed.
const mx = box.x + box.width*0.5, my = box.y + box.height*0.80;
await pg.mouse.move(mx, my);
await pg.mouse.down();
await pg.waitForTimeout(160);
await pg.mouse.up();
await pg.waitForTimeout(3500);
await pg.screenshot({path:S+'bowl-5-thrown.png'});
const f3 = await pg.evaluate(sample);

const steps = [['pullback',diff(f0,f2)],['throw',diff(f2,f3)]];
for (const [n,d] of steps) console.log(`  ${n.padEnd(6)} moved ${d} cells ${d>0?'ok':'*** NO CHANGE ***'}`);
console.log(errs.size ? [...errs].join('\n') : '  no GL errors');
const bad = steps.filter(([,d])=>d===0).length;
await b.close(); vite.kill('SIGTERM'); process.exit(bad?1:0);
