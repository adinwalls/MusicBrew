const {chromium}=require('playwright');const fs=require('fs');
(async()=>{
  const dir=process.argv[2],out=process.argv[3];fs.mkdirSync(out,{recursive:true});
  const env=JSON.parse(fs.readFileSync(dir+'/env.json'));
  const b=await chromium.launch();
  for(const [file,theme] of [['scene-copper.html','dark'],['scene.html','light']]){
    const p=await b.newPage({viewport:{width:1280,height:720},deviceScaleFactor:2});
    await p.goto('file://'+dir+'/'+file);await p.evaluate(()=>document.fonts.ready);
    await p.evaluate(e=>window.setEnv(e),env);
    await p.addStyleTag({content:'.cap,.cursor,.ripple{display:none!important}'});
    const at=async(t)=>p.evaluate(([t,f])=>window.setT(t,f),[t,Math.round(t*30)]);
    const shot=async(name,clip)=>p.screenshot({path:`${out}/${name}-${theme}.jpg`,type:'jpeg',quality:90,clip});
    await at(19.6);await shot('01-full-interface');
    await at(14.35);await shot('02-add-instruments');
    await at(19.6);await shot('03-new-parts',{x:30,y:64,width:1220,height:372});
    await shot('04-drummer',{x:30,y:534,width:1220,height:186});
    await shot('05-transport',{x:30,y:0,width:1220,height:64});
    await at(1.0);await shot('00-title');
    await p.close();
  }
  await b.close();console.log('done')})();
