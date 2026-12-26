const {chromium}=require('/opt/npm-tools/node_modules/playwright');const fs=require('fs');
(async()=>{
 let t=0n;let mem;const wasi={clock_time_get:(i,p,o)=>{new DataView(mem.buffer).setBigUint64(o,t,true);return 0},fd_write:(f,i,n,o)=>{new DataView(mem.buffer).setUint32(o,0,true);return 0},proc_exit(){}};
 const px=o=>new Proxy(o,{get:(a,k)=>k in a?a[k]:()=>0});
 const {instance}=await WebAssembly.instantiate(fs.readFileSync('/tmp/midi.wasm'),{wasi_snapshot_preview1:px(wasi),env:px({})});const x=instance.exports;mem=x.memory;x._initialize&&x._initialize();x.web_master(2800);x.web_boot();
 const R=process.env.RENDER;const step=n=>{for(let i=0;i<n;i++){t+=2902494n;x[R](128)}};step(400);
 let frames=0;
 const send=b=>{frames++;new Uint8Array(mem.buffer,x.web_sx_in_buf(),b.length).set(b);x.web_sx_in(b.length);step(20);const n=x.web_sx_out_len();const o=[...new Uint8Array(mem.buffer,x.web_sx_out_buf(),n)];x.web_sx_out_clear();const r=[];let c=[];for(const y of o){c.push(y);if(y===0xf7){r.push(c);c=[]}}return r};
 const b=await chromium.launch({executablePath:'/usr/bin/google-chrome',args:['--no-sandbox']});const cx=await b.newContext({viewport:{width:900,height:1100},acceptDownloads:true});const p=await cx.newPage();const err=[];p.on('pageerror',e=>err.push(e.message));p.on('dialog',d=>d.accept());
 await p.exposeFunction('fm1send',send);
 await p.addInitScript(()=>{const i={name:'pump FM-1',id:'a',onmidimessage:null},d={name:'Other synth',id:'c',send(){}},o={name:'pump FM-1',id:'b',send:async a=>{for(const f of await fm1send(a))i.onmidimessage({data:Uint8Array.from(f),target:i})}};navigator.requestMIDIAccess=async()=>({inputs:new Map([['a',i]]),outputs:new Map([['c',d],['b',o]])})});
 await p.goto('http://127.0.0.1:8123/index.html');const st=()=>p.textContent('#status');const ok=(c,m)=>{if(!c)process.exitCode=1;console.log((c?'  ok ':'FAIL ')+m)};
 await p.click('#connect');await p.waitForTimeout(500);ok(/Connected: pump r31/.test(await st()),await st());
 await p.click('#keep');await p.waitForTimeout(500);ok(/Stored/.test(await st()),await st());
 const [d1]=await Promise.all([p.waitForEvent('download'),p.click('#export')]);await d1.saveAs('/tmp/out1.json');const o1=JSON.parse(fs.readFileSync('/tmp/out1.json'));ok(o1.engines.length===2&&o1.engines[0].engine==='porbit'&&Object.keys(o1.engines[0].p).length===30,'file: '+o1.engines.map(e=>e.name+' '+e.engine)+' cutoff '+o1.engines[0].p.cutoff);
 // a Thunder Plus song with pads and presets on all five engines, every factory preset of pump's
 globalThis.PUMP_SYNTH_META=null;(0,eval)(fs.readFileSync((process.env.THUNDER||'/home/claude/matthettich/thunder-plus')+'/beta/pump/synth/pump-synth-meta.js','utf8'));const M=PUMP_SYNTH_META.synth;
 const E=['orbit','modal','wob','zip','coil','acid','phase','gloss'];const full=(k,v)=>Object.assign(Object.fromEntries(M[k].params.map(q=>[q.s,q.def])),v);const eng=[];
 for(const k of E){const key=Object.keys(M[k]).find(z=>Array.isArray(M[k][z])&&M[k][z][0]&&M[k][z][0].v);for(const q of M[k][key].filter(q=>k!=='phase'||q.v.engine===2).slice(k==='orbit'?1:0,k==='orbit'?11:k==='acid'?3:k==='gloss'?2:k==='phase'?4:9))eng.push({name:q.n,engine:'p'+k,p:full(k,q.v),drive:0})}
 fs.writeFileSync('/tmp/in.json',JSON.stringify({app:'thunder-presets',v:1,voices:[{name:'My pad',v:{engine:'pcoill',pcoill:full('coil',{model:5}),drive:2,layers:[]}},{name:'Bass',v:{engine:'bass',bass:{},layers:[]}}],layers:[],engines:eng}));
 await p.setInputFiles('#file','/tmp/in.json');await p.waitForTimeout(300);ok(/Found 56/.test(await st()),await st());
 await p.screenshot({path:'/tmp/out/p1.png'});
 await p.click('#storeall');await p.waitForTimeout(4000);console.log('   ',await st());ok(await p.locator('#fm li').count()===56,'56 places full (one was taken): '+await p.locator('#fm li').count());
 // and back out: the same settings
 const [d2]=await Promise.all([p.waitForEvent('download'),p.click('#export')]);await d2.saveAs('/tmp/out2.json');const o2=JSON.parse(fs.readFileSync('/tmp/out2.json')).engines.filter((e,i)=>i%2===0);
 let worst=0,n=0,at='';for(const s of eng){const g=o2.findLast(e=>e.engine===s.engine&&e.name===s.name.toUpperCase().normalize('NFKD').replace(/[^\x20-\x7e]/g,'').trim().slice(0,16).trimEnd());if(!g)continue;n++;for(const q of M[s.engine.slice(1)].params){if(!(q.s in g.p))continue;const a=s.p[q.s],c=g.p[q.s],hi=s.engine==='pcoil'&&q.s==='model'?3:s.engine==='pcoil'&&q.s==='voices'?4:s.engine==='pphase'&&q.s==='voices'?8:q.max;const want=Math.min(a,hi),f=v=>q.scale==='log'&&q.min>0?Math.log(v/q.min)/Math.log(q.max/q.min):(v-q.min)/(q.max-q.min);const w=Math.abs(f(want)-f(c));if(w>worst){worst=w;at=s.engine+' '+q.s+' '+a+' -> '+c}}}
 ok(n===55&&worst<2e-3,n+' presets there and back, furthest setting off by '+(100*worst).toFixed(4)+' % of its range ('+at+')');
 await p.locator('#fm li button',{hasText:'Play'}).nth(30).click();await p.waitForTimeout(400);ok(/Playing/.test(await st()),await st());
 await p.locator('#fm li button',{hasText:'Delete'}).nth(0).click();await p.waitForTimeout(600);ok(await p.locator('#fm li').count()===55,await st());
 // a delete after the place was given to another preset is refused
 {const u=await p.locator('#fm li').count();const first=await p.locator('#fm li span').nth(1).textContent();const at=await p.evaluate(()=>list[0].at);const snd=await p.evaluate(()=>encode({eng:0,name:'SOMEONE ELSE',v:{}}));const ck=await p.evaluate(()=>list[0].check);send([0xf0,0x7d,0x50,0x4d,3,at,...snd,0xf7]);await p.waitForTimeout(200);send([0xf0,0x7d,0x50,0x4d,4,at,...ck,0xf7]);await p.waitForTimeout(200);send([0xf0,0x7d,0x50,0x4d,3,at,...snd,0xf7]);await p.waitForTimeout(200);await p.locator('#fm li button',{hasText:'Play'}).nth(0).click();await p.waitForTimeout(600);ok(/another preset now/.test(await st()),'not played: '+await st());await p.locator('#fm li button',{hasText:'Delete'}).nth(0).click();await p.waitForTimeout(600);ok(/another preset now/.test(await st()),await st());await p.click('#connect');await p.waitForTimeout(700);ok(await p.locator('#fm li').count()===u,'nothing was lost: '+u)}
 await p.setViewportSize({width:390,height:844});await p.evaluate(()=>scrollTo(0,0));await p.screenshot({path:'/tmp/out/p2.png'});ok(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'fits a phone');
 console.log('page errors',err,'messages',frames);
 // the file in Thunder Plus itself
 const q=await cx.newPage();q.on('pageerror',e=>console.log('TP error',e.message.slice(0,120)));await q.goto('http://127.0.0.1:8124/index.html');await q.waitForTimeout(5000);
 const txt=JSON.parse(fs.readFileSync('/tmp/out2.json','utf8'));
 await q.setInputFiles('#presetIn','/tmp/out2.json');await q.waitForTimeout(300);
 const toast=await q.evaluate(()=>[...document.querySelectorAll('[class*=toast],#toast')].map(e=>e.textContent).filter(Boolean).join(' | '));console.log('Thunder Plus says:',toast.slice(0,200));await q.waitForTimeout(3000);
 const eg=await q.evaluate(()=>{for(let i=0;i<localStorage.length;i++){const v=localStorage.getItem(localStorage.key(i));if(v&&v.includes('"porbitl"')&&v.includes('"presets"')){const j=JSON.parse(v);const o=j.presets||(j.song&&j.song.presets)||(j.S&&j.S.presets);return o&&o.engines}}return null});
 if(eg){let bad=0,k=0;for(const e of txt.engines){if(!eg.some(z=>z.engine===e.engine&&z.name===e.name&&JSON.stringify(z.p)===JSON.stringify(e.p)))bad++;k++}ok(bad===0&&eg.length===txt.engines.length,'in its song: '+eg.length+' engine presets, '+bad+' of '+k+' differ')}else ok(false,'song not in localStorage',await q.evaluate(()=>Object.keys(localStorage).join(',').slice(0,300)));
 // the drums: a beat with everything in it to the FM-1, out as a project, into Thunder Plus, and back
 {const r=await p.evaluate(async()=>{const L=()=>Array(64).fill(null),st=(hard,o={})=>({hard,hits:1,chance:8,note:0,locks:{},...o}),t={len:40,rate:3,swing:20,lanes:[L(),L(),L(),L(),L()]};
   t.lanes[0][0]=st(3);t.lanes[0][8]=st(2);t.lanes[0][35]=st(1);t.lanes[1][4]=st(3,{hits:3});t.lanes[1][12]=st(2,{chance:4});t.lanes[2][2]=st(2,{locks:{17:5}});t.lanes[2][3]=st(1,{locks:{17:14}});t.lanes[3][7]=st(2,{locks:{0:50}});t.lanes[4][0]=st(3,{note:29});t.lanes[4][39]=st(2,{note:48});
   const b=DR.beatTo(t);await put(2,b.steps);await put(10,b.locks);const back=DR.beatFrom((await ask(6,2)).slice(1),(await ask(6,10)).slice(1));
   const s=await sounds();s.drums[1].kit=6;s.drums[1].knob[4]=-60;s.drums[3].knob[12]=80;s.bass.drive=70;s.bass.pitch=45;s.pump=55;await put(16,DR.soundsTo(s));const s2=await sounds();s2.tempo=s.tempo;
 const w=DR.unpack(b.locks);w[0]=127;w[1]=4;w[2]=4;w[3]=128;await put(15,DR.pack(w));const junk=DR.unpack((await ask(6,15)).slice(1)).slice(0,4).join();  let bad='';try{await put(2,b.steps.slice(1))}catch(e){bad=e.message}
   return {same:JSON.stringify(back)===JSON.stringify(t),kit:JSON.stringify(s)===JSON.stringify(s2),bad,t,junk}});
  ok(r.same,'a beat there and back');ok(r.kit,'the drum sounds there and back');ok(r.junk==='0,0,0,0','a lock to a kit there isn’t is left out');ok(/understand/.test(r.bad),'half a beat is refused: '+r.bad);
  const [d3]=await Promise.all([p.waitForEvent('download'),p.click('#drproj')]);await d3.saveAs('/tmp/beats.thunder');await p.waitForTimeout(200);console.log('   ',await st());
  const [d4]=await Promise.all([p.waitForEvent('download'),p.click('#drkit')]);await d4.saveAs('/tmp/kit.json');
  const h=await cx.newPage();h.on('dialog',d=>d.accept());h.on('pageerror',e=>console.log('TP error',e.message.slice(0,160)));await h.goto('http://127.0.0.1:8124/index.html');await h.waitForTimeout(4000);await h.setInputFiles('#projIn','/tmp/beats.thunder');await h.waitForTimeout(3000);await h.evaluate(()=>{const c=[...document.querySelectorAll('button')].find(b=>/^(open|replace|load|yes|ok|discard)/i.test(b.textContent.trim())&&b.offsetParent);if(c)c.click()});await h.waitForTimeout(2500);
  await h.screenshot({path:'/tmp/out/tp1.png'});
  const got=await h.evaluate(()=>{const o={};for(let i=0;i<localStorage.length;i++){const k=localStorage.key(i);const v=localStorage.getItem(k);if(v&&v.includes('FM-1 beats')&&v.includes('"phrases"'))try{const j=JSON.parse(v);o.song=[j,j.song,j.S].find(x=>x&&Array.isArray(x.phrases))||o.song}catch(e){}if(v&&v.includes('FM-1 kit')&&v.includes('voices'))try{const j=JSON.parse(v);if(j.voices)o.kit=j}catch(e){}}return o});
  ok(got.song&&got.kit,'Thunder Plus opened the project');
  if(got.song&&got.kit){fs.writeFileSync('/tmp/tpback.json',JSON.stringify({app:'thunder-project',v:1,song:got.song,kit:got.kit}));
   await p.setInputFiles('#file','/tmp/tpback.json');await p.waitForTimeout(400);console.log('   ',await st(),'|',await p.textContent('#drhelp'));const L=await p.evaluate(()=>[...document.querySelectorAll('#lanes select')].map(s=>s.selectedOptions[0].textContent));console.log('   ',L.join(', '));
   await p.selectOption('#into',{value:'4'});await p.click('#sendbeat');await p.waitForTimeout(500);console.log('   ',await st());
   const back=await p.evaluate(async()=>DR.beatFrom((await ask(6,4)).slice(1),(await ask(6,12)).slice(1)));back.len=back.len;const A=JSON.stringify(r.t),B=JSON.stringify(back);ok(A===B,'the same beat came back through Thunder Plus');if(A!==B)console.log(A.replace(/null,/g,'').slice(0,900)+'\n'+B.replace(/null,/g,'').slice(0,900));
   await p.click('#sendkit');await p.waitForTimeout(1500);console.log('   ',await st());const q2=await p.evaluate(async()=>{const s=await sounds();return s.drums.map((d,n)=>KITS[d.kit].name+' '+d.knob.map((x,i)=>x?Object.keys(DR.K)[i]+x:'').filter(Boolean).join(' '))});console.log('    '+q2.join('\n    '))}
  {await p.setInputFiles('#file','/tmp/kit.json');await p.waitForTimeout(400);const L=await p.evaluate(()=>[tpSong&&tpSong.pads.length,[...document.querySelectorAll('#lanes select')].map(s=>s.selectedOptions[0].textContent).join()]);await p.click('#sendkit');await p.waitForTimeout(1500);const q=(await p.evaluate(async()=>(await sounds()).bass.pitch));ok(L[0]===5&&L[1]==='KICK,SNARE,HAT,PERC,BASS'&&q===45,'its own kit file comes back, the bass at its PITCH: '+L+' '+q)}
  await p.evaluate(()=>{document.getElementById('h3').scrollIntoView()});await p.screenshot({path:'/tmp/out/p3.png'});ok(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'still fits a phone');
 }
 await b.close()})()
