const {chromium}=require('playwright');const fs=require('fs');
const CSS=`.cap,.cursor,.ripple{display:none!important}
.panel{transform:none!important;padding:0!important;gap:0!important}
.tabs{display:flex;border-bottom:1px solid var(--border)}
.tabs span{flex:1;text-align:center;padding:11px 0 9px;font-size:12px;font-weight:600;color:var(--sub)}
.tabs span.on{color:var(--text);box-shadow:inset 0 -2px 0 var(--accent)}
.ctx{display:flex;align-items:center;gap:8px;margin:12px 16px 4px;font-size:11px;color:var(--label);letter-spacing:1.4px}
.ctx b{letter-spacing:0;font-size:12px;font-weight:600;color:var(--text);background:var(--card);border:1px solid var(--card-border);border-radius:999px;padding:3px 10px}
.chat{flex:1;min-height:0;overflow:hidden;padding:8px 16px;display:flex;flex-direction:column;justify-content:flex-end;gap:9px}.chat>*{flex:none}
.me{align-self:flex-end;max-width:82%;background:var(--accent);color:var(--accent-fg);padding:8px 12px;border-radius:12px 12px 3px 12px;font-size:13px;font-weight:500;line-height:1.35}
.ai{align-self:flex-start;max-width:92%;font-size:13px;line-height:1.4;color:var(--text)}
.rcard{border:1px solid var(--card-border);background:var(--card);border-radius:10px;padding:10px 12px;margin-top:6px}
.rcard .h{display:flex;justify-content:space-between;align-items:center;font-size:12px;font-weight:700;margin-bottom:6px}
.rcard .h small{font-weight:600;font-size:10px;letter-spacing:1px;color:var(--label)}
.rcard .row{display:flex;justify-content:space-between;align-items:center;font-size:12px;padding:4px 0;border-top:1px solid var(--card-border)}
.rcard .row:first-of-type{border-top:0}
.rcard .row em{font-style:normal;color:var(--sub);font-size:11px}
.acts{display:flex;gap:6px;margin-top:8px}
.acts span{font-size:11px;font-weight:600;padding:4px 10px;border-radius:6px;border:1px solid var(--card-border);background:var(--win)}
.acts span.p{background:var(--accent);color:var(--accent-fg);border-color:var(--accent)}
.sugg{display:flex;flex-wrap:wrap;gap:6px;padding:4px 16px 8px}
.sugg span{font-size:11px;padding:4px 9px;border-radius:999px;border:1px solid var(--card-border);color:var(--sub)}
.input{margin:0 16px 14px;display:flex;align-items:center;gap:8px;border:1px solid var(--card-border);background:var(--win);border-radius:10px;padding:9px 10px 9px 12px;font-size:13px;color:var(--label)}
.input .send{margin-left:auto;width:28px;height:28px;border-radius:8px;background:var(--accent);display:flex;align-items:center;justify-content:center;color:var(--accent-fg)}
.kbd{font-size:10px;font-weight:600;border:1px solid currentColor;border-radius:4px;padding:1px 4px;opacity:.7;margin-left:4px}
.rb.asst{position:relative;box-shadow:0 0 0 2px var(--accent),0 0 14px var(--glow),0 2px 4px rgba(0,0,0,.35)}
.tip{position:absolute;top:52px;right:-6px;white-space:nowrap;background:rgba(20,22,26,.94);color:#F4F1EA;font-size:12px;font-weight:600;padding:6px 10px;border-radius:7px;box-shadow:0 6px 16px rgba(0,0,0,.35);display:flex;align-items:center;gap:6px;z-index:50}
.tip::before{content:'';position:absolute;top:-5px;right:20px;border:5px solid transparent;border-top:0;border-bottom-color:rgba(20,22,26,.94)}
.tip .kbd{opacity:.85;margin-left:2px}
.ask{margin-left:auto;font-size:10px;font-weight:700;padding:3px 7px;border-radius:6px;border:1px solid var(--accent);color:var(--text)}`;
const PANEL=`<div class="tabs"><span>Library</span><span>Loops</span><span>Inspector</span><span class="on">Assistant</span></div>
<div class="ctx">LOOKING AT <b>Whole song</b><b>Crunchy Rhythm</b></div>
<div class="chat">
 <div class="me">Can you add a band behind this? Indie, not too busy.</div>
 <div class="ai">I read 110 BPM, A minor and Am F C G from your guitar, and wrote parts for the chorus.
  <div class="rcard"><div class="h">3 instrument parts added <small>BARS 7–11</small></div>
   <div class="row">Bass <em>Finger bass</em></div><div class="row">Keys <em>Electric piano</em></div><div class="row">Strings <em>String section</em></div>
   <div class="acts"><span class="p">Play</span><span>Re-roll</span><span>Undo</span></div></div></div>
 <div class="me">The guitar is too clean. Warmer, just breaking up.</div>
 <div class="ai">These amp captures from your TONE3000 favourites fit that:
  <div class="rcard"><div class="h">Tones <small>POWERED BY TONE3000</small></div>
   <div class="row">British crunch, low gain <em>Amp + cab</em></div><div class="row">Edge-of-breakup combo <em>Amp</em></div>
   <div class="acts"><span class="p">Try on guitar</span><span>Browse on TONE3000</span></div></div></div>
</div>
<div class="sugg"><span>Lighter drums in the chorus</span><span>Find a bass tone</span><span>Add strings to the bridge</span></div>
<div class="input">Ask about your song…<span class="send"><svg width="14" height="14" viewBox="0 0 24 24" fill="currentColor"><path d="M3 20l18-8L3 4v6l12 2-12 2z"/></svg></span></div>`;
(async()=>{
  const dir=process.argv[2],out=process.argv[3];fs.mkdirSync(out,{recursive:true});
  const env=JSON.parse(fs.readFileSync(dir+'/env.json'));const b=await chromium.launch();
  for(const [file,theme] of [['scene-copper.html','dark'],['scene.html','light']]){
    const p=await b.newPage({viewport:{width:1280,height:720},deviceScaleFactor:2});
    await p.goto('file://'+dir+'/'+file);await p.evaluate(()=>document.fonts.ready);
    await p.evaluate(e=>window.setEnv(e),env);await p.evaluate(()=>window.setT(19.6,588));
    await p.addStyleTag({content:CSS});
    await p.evaluate(([html])=>{
      document.getElementById('panel').innerHTML=html;
      const a=document.getElementById('add');a.className='rb asst';a.setAttribute('aria-label','Assistant');a.innerHTML='<svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linejoin="round"><path d="M4 5h16v11H9l-5 4z"/></svg>';
      if(window.__tip){const t=document.createElement('div');t.className='tip';t.innerHTML='Assistant <span class="kbd">Ctrl+Space</span>';a.appendChild(t)}
      const gt=[...document.querySelectorAll('.trk')].find(t=>t.textContent.includes('Crunchy'));
      const s=document.createElement('span');s.className='ask';s.textContent='Ask';gt.appendChild(s);
    },[PANEL]);
    await p.screenshot({path:`${out}/06-assistant-${theme}.jpg`,type:'jpeg',quality:90});
    await p.screenshot({path:`${out}/07-assistant-panel-${theme}.jpg`,type:'jpeg',quality:90,clip:{x:900,y:0,width:350,height:720}});
    await p.evaluate(()=>{window.__tip=1;const a=document.getElementById('add');const t=document.createElement('div');t.className='tip';t.innerHTML='Assistant <span class="kbd">Ctrl+Space</span>';a.appendChild(t)});
    await p.screenshot({path:`${out}/08-assistant-button-hover-${theme}.jpg`,type:'jpeg',quality:90,clip:{x:560,y:0,width:690,height:150}});
    await p.close();
  }
  await b.close();console.log('done')})();
