import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
const vite=spawn('npx',['vite','--port','5193','--strictPort'],{cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));
const b=await chromium.launch({headless:true,args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
const pg=await b.newPage({viewport:{width:1280,height:800}});
pg.on('console',m=>{const t=m.text(); if(t.includes('[cart]')) console.log(t.slice(0,160));});
await pg.goto('http://127.0.0.1:5193/#/play/minigolf');
await pg.click('#start');
await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
await pg.waitForTimeout(3000);
const sample=()=>{const c=document.querySelector('canvas.screen');const o=document.createElement('canvas');
 o.width=32;o.height=18;const x=o.getContext('2d',{willReadFrequently:true});x.drawImage(c,0,0,32,18);
 const d=x.getImageData(0,0,32,18).data;const s=[];for(let i=0;i<d.length;i+=4)s.push((d[i]<<16)|(d[i+1]<<8)|d[i+2]);return s;};
const before=await pg.evaluate(sample);
// hold DOWN to build power (down = KeyS in DEFAULT_KEYMAP), then confirm
for (const k of ['KeyS','KeyS','KeyS']) { await pg.keyboard.down(k); await pg.waitForTimeout(400); await pg.keyboard.up(k); await pg.waitForTimeout(120); }
const mid=await pg.evaluate(sample);
await pg.keyboard.down('Comma'); await pg.waitForTimeout(200); await pg.keyboard.up('Comma');
await pg.waitForTimeout(1200);
const after=await pg.evaluate(sample);
const d=(a,b)=>{let n=0;for(let i=0;i<a.length;i++) if(a[i]!==b[i])n++;return n;};
console.log('after holding DOWN:', d(before,mid), ' after confirm:', d(mid,after));
await pg.screenshot({path:'/home/monteslu/code/cliemu/games-for-dad/web/play-shots/bowl-pad.png'});
await b.close(); vite.kill('SIGTERM'); process.exit(0);
