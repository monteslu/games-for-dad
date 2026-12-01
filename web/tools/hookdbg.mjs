import { spawn } from 'node:child_process';
import { chromium } from 'playwright';
const vite=spawn('npx',['vite','--port','5201','--strictPort'],{cwd:'/home/monteslu/code/cliemu/games-for-dad/web',stdio:'ignore'});
await new Promise(r=>setTimeout(r,6000));
const b=await chromium.launch({headless:true,args:['--use-angle=gl','--use-gl=angle','--ignore-gpu-blocklist','--enable-gpu']});
const pg=await b.newPage({viewport:{width:1280,height:800},hasTouch:true});
pg.on('console',m=>{const t=m.text(); if(t.includes('[hook]')) console.log(t.replace(/^\[cart\]\s*/,'').slice(0,150));});
await pg.goto('http://127.0.0.1:5201/#/play/bowling');
await pg.click('#start');
await pg.waitForSelector('#overlay',{state:'detached',timeout:120000});
await pg.waitForTimeout(3500);
const box=await pg.locator('canvas.screen').boundingBox();
const x0=box.x+box.width*0.42, y0=box.y+box.height*0.58;
await pg.mouse.move(x0,y0); await pg.mouse.down();
for(let i=1;i<=12;i++){ await pg.mouse.move(x0-i*16, y0); await pg.waitForTimeout(30); }
await pg.mouse.up(); await pg.waitForTimeout(700);
await pg.waitForTimeout(150);   // early tap = strong spin
const mx=box.x+box.width*0.5, my=box.y+box.height*0.80;
await pg.mouse.move(mx,my); await pg.mouse.down(); await pg.waitForTimeout(150); await pg.mouse.up();
await pg.waitForTimeout(6000);
await b.close(); vite.kill('SIGTERM'); process.exit(0);
