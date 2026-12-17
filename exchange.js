// QLC+ workspace -> independent, absolute DMX frames. Never execute scripts or load media.
function fromQLC(xml){
 if(/<!ENTITY/i.test(xml))throw Error('Entidades XML no admitidas')
 const doc=new DOMParser().parseFromString(xml,'application/xml')
 const engine=doc.querySelector('Workspace > Engine')
 if(!engine||doc.querySelector('parsererror'))throw Error('Workspace QLC+ inválido')
 const children=(node,tag)=>Array.from(node.children).filter(e=>e.localName===tag)
 const attr=(node,k)=>node.getAttribute(k)
 const num=s=>{if(!/^\d+$/.test(s))throw Error('Número QLC+ inválido');return Number(s)}
 const fixtures=new Map(),unknown=[]
 const rig=children(engine,'Fixture').map((f,i)=>{
  const field=k=>f.querySelector(k)?.textContent.trim()
  const count=num(field('Channels')),model=field('Model')
  if(count>512||fixtures.has(field('ID')))throw Error('Luminaria inválida')
  fixtures.set(field('ID'),i)
  let map=model==='LPC010N'&&count===8?'DRGBWXXX':model==='200W COB LED'&&count===6?'DXXXXX':count===1&&/dimmer/i.test(model)?'D':null
  if(!map)unknown.push(field('Name'))
  return {name:field('Name')||model,ch:[...(map||'X'.repeat(count))],a:1+num(field('Address')),u:num(field('Universe')),x:80+i%10*101,y:80+Math.floor(i/10)%5*110}
 })
 validate(rig)
 if(!rig.length)throw Error('Sin luminarias')
 const scenes=new Map(),functions=children(engine,'Function'),bank=new Map(),bindings={},used=new Set()
 const type=f=>attr(f,'Type'),id=f=>attr(f,'ID')
 const make=(f,frames,extra={})=>({name:attr(f,'Name')||'Cue '+id(f),frames,beats:1,fade:0,color:'#598ff1',...extra})
 for(const f of functions.filter(f=>type(f)==='Scene')){
  let frame=rig.map(f=>f.ch.map(()=>0))
  for(const v of children(f,'FixtureVal')){
   const row=frame[fixtures.get(id(v))]
   let vals=v.textContent.trim().split(',').map(s=>num(s.trim()))
   for(let k=0;k<vals.length;k+=2){
    if(!row||vals[k]>=row.length||!(vals[k+1]<=255))throw Error('Canal inválido en '+id(f))
    row[vals[k]]=vals[k+1]
   }
  }
  const fadeMs=Number(f.querySelector('Speed')?.getAttribute('FadeIn'))||0
  scenes.set(id(f),make(f,[frame],{fadeMs}))
 }
 let skipped=0
 for(const f of functions.filter(f=>type(f)!=='Scene')){
  const show=type(f)==='Show',tracks=children(f,'Track').filter(t=>!['1','true'].includes(attr(t,'isMute')?.toLowerCase()))
  if(show?tracks.length!==1:type(f)!=='Chaser'||f.querySelector('Direction')?.textContent!=='Forward'||f.querySelector('RunOrder')?.textContent!=='Loop'){skipped++;continue}
  const steps=show?children(tracks[0],'ShowFunction').sort((a,b)=>+attr(a,'StartTime')-attr(b,'StartTime')):children(f,'Step')
  let end=0,frames=[],times=[],fades=[],refs=[]
  for(const s of steps){
   const ref=show?id(s):s.textContent.trim(),q=scenes.get(ref)
   const at=show?num(attr(s,'StartTime')):end,duration=num(attr(s,show?'Duration':'Hold'))
   if(!q||!duration||Math.abs(at-end)>1)break
   refs.push(ref);frames.push(q.frames[0]);times.push(at);fades.push(show?q.fadeMs:num(attr(s,'FadeIn')));end=at+duration
  }
  if(!frames.length||frames.length!==steps.length){skipped++;continue}
  refs.forEach(r=>used.add(r))
  bank.set(id(f),make(f,frames,{times,fades,end,loop:!show,color:show?'#a385ff':'#12bca1'}))
 }
 const cues=[],routes=new Map()
 function include(ref){
  const q=bank.get(ref)||scenes.get(ref)
  if(!q)return
  if(!routes.has(ref)){routes.set(ref,cues.length);cues.push(q)}
  return routes.get(ref)
 }
 for(const b of doc.querySelectorAll('VirtualConsole Button')){
  const i=include(b.querySelector('Function')?.getAttribute('ID'))
  const channel=Number(b.querySelector('Input')?.getAttribute('Channel'))
  if(i!==undefined&&channel>=128&&channel<256&&attr(b,'Caption')?.trim().split(/\s/)[0]===String(channel-128))bindings['N1/'+(channel-128)]=i
 }
 for(const ref of bank.keys())include(ref)
 for(const ref of scenes.keys())if(!used.has(ref))include(ref)
 if(!cues.length)throw Error('Sin escenas compatibles')
 return {rig,cues,bindings,bpm:120,report:scenes.size+' escenas fuente · '+bank.size+' secuencias · '+skipped+' funciones omitidas · '+unknown.length+' perfiles manuales X. Canales ausentes en cero. Revisá MIDI y direcciones antes de emitir.'}
}
function timeline(q,ms,initial){
 const repeated=q.loop&&ms>=q.end
 if(q.loop)ms%=q.end
 else if(q.end&&ms>=q.end)return initial.map(row=>row.map(()=>0))
 let lo=0,hi=q.frames.length
 while(lo+1<hi){let mid=(lo+hi)>>1;if(q.times[mid]<=ms)lo=mid;else hi=mid}
 const duration=q.fades?.[lo]??q.fadeMs
 const mix=duration?Math.min(1,(ms-(q.times?.[lo]||0))/duration):1
 const prev=lo?q.frames[lo-1]:repeated?q.frames.at(-1):initial
 return mix===1?q.frames[lo]:q.frames[lo].map((row,j)=>row.map((x,k)=>clamp(prev[j][k]*(1-mix)+x*mix)))
}
function checkBank(d){
 validate(d.rig)
 const positive=n=>Number.isFinite(n)&&n>=0
 if(!d.rig.length||!Array.isArray(d.cues)||!d.cues.every(q=>typeof q.name==='string'&&/^#[a-f0-9]{6}$/i.test(q.color)&&positive(q.fade)&&Number.isFinite(q.beats)&&q.beats>0&&
 (q.fadeMs===undefined||positive(q.fadeMs))&&
 (q.times===undefined?(!q.end&&!q.loop):Array.isArray(q.times)&&q.times.length===q.frames.length&&q.times[0]===0&&positive(q.end)&&q.end>q.times.at(-1)&&q.times.every((t,i)=>positive(t)&&(!i||t>q.times[i-1])&&positive(q.fades[i])))&&
 Array.isArray(q.frames)&&q.frames.length&&q.frames.every(row=>row.length===d.rig.length&&row.every((r,i)=>r.length===d.rig[i].ch.length&&r.every(x=>Number.isInteger(x)&&x>=0&&x<=255)))))throw Error('Escena inválida')
}
function download(data,name){
 let a=document.createElement('a')
 a.href=URL.createObjectURL(new Blob([JSON.stringify(data)],{type:'application/json'}))
 a.download=name+'.json';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1500)
}
$('save').onclick=()=>download({rig,cues,bindings,bpm:+$('bpm').value},'G-Light')
$('exportCue').onclick=()=>active?download({kind:'scene',rig,cues:[active]},active.name.replace(/[^a-z0-9áéíóúñ -]/gi,'_')+'.glscene'):alert('Activá la escena que querés guardar')
$('open').onclick=()=>{if(!locked())$('file').click()}
$('file').onchange=async e=>{
 try{
  const file=e.target.files[0];e.target.value=''
  if(!file)return
  const raw=await file.text(),d=/^\s*</.test(raw)?fromQLC(raw):JSON.parse(raw)
  checkBank(d)
  if(locked())return
  const patch=r=>JSON.stringify(r.map(f=>[f.u,f.a,f.ch]))
  if(d.kind==='scene'&&patch(rig)===patch(d.rig)){
   cues.push(...d.cues);deck();$('log').textContent='Escena agregada al banco';return
  }
  if(!confirm(d.rig.length+' luminarias · '+d.cues.length+' botones · '+Object.keys(d.bindings||{}).length+' asignaciones MIDI. '+(d.report||'')+' ¿Reemplazar proyecto actual y descartar cambios sin guardar?'))return
  if(control)arm(false)
  rig=d.rig;reset();bindings=d.bindings||{};cues=d.cues;$('bpm').value=d.bpm||120;deck()
 }catch(err){alert(err.message)}
}
$('listen').onclick=async()=>{
 if(armed||control||!rig.length)return alert('Desactivá las salidas y prepará el patch primero.')
 const required={},patch=rig,button=$('listen')
 for(const f of rig)required[f.u]=Math.max(required[f.u]||0,f.a+f.ch.length-1)
 try{
  button.disabled=true;button.textContent='Escuchando 5 s…'
  const r=await fetch('/capture',{method:'POST',headers:{'x-gl':key},body:JSON.stringify(required)})
  if(!r.ok)throw Error('Faltan datos Art-Net. Revisá universos, direcciones, firewall y disponibilidad de UDP 6454.')
  const {source,frames}=await r.json()
  if(patch!==rig||control||armed)throw Error('Cambió la configuración. Repetí la captura.')
  const name=prompt('Fuente '+source+' · Guardar en el banco sin activar','Captura '+(cues.length+1))
  if(name){
   cues.push({name,frames:[rig.map(f=>frames[f.u].slice(f.a-1,f.a-1+f.ch.length))],color:'#25c2a5',beats:1,fade:0})
   deck()
  }
 }catch(e){alert(e.message)}
 finally{button.disabled=false;button.textContent='Capturar Art-Net'}
}
