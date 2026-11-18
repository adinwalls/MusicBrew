const {chromium}=require('playwright');const fs=require('fs');
(async()=>{
  const dir=process.argv[2],only=process.argv[3]?process.argv[3].split(',').map(Number):null;
  const b=await chromium.launch();const p=await b.newPage({viewport:{width:1280,height:720},deviceScaleFactor:1.5});
  p.on('pageerror',e=>console.log('PAGEERR',e.message));
  await p.goto('file://'+dir+'/'+(process.env.SCENE||'scene.html'));await p.evaluate(()=>document.fonts.ready);
  await p.evaluate(e=>window.setEnv(e),JSON.parse(fs.readFileSync(dir+'/env.json')));
  fs.mkdirSync(dir+'/frames',{recursive:true});
  const N=780,list=only||[...Array(N).keys()];
  for(const f of list){await p.evaluate(([t,f])=>window.setT(t,f),[f/30,f]);
    await p.screenshot({path:dir+'/frames/'+(only?'probe_':'f')+String(f).padStart(4,'0')+'.jpg',type:'jpeg',quality:92});
    if(!only&&f%120===0)console.log('frame',f)}
  await b.close();console.log('done')})();
