const test=require('node:test'),assert=require('node:assert/strict'),vm=require('node:vm'),fs=require('node:fs'),packet=require('../bridge.cjs')
const src=fs.readFileSync(__dirname+'/../G-Light.html','utf8')
const midi=src.slice(src.indexOf('const held='),src.indexOf('let clockPort'))
function setup(){
 const c={bindings:{'CC1/7':'master','CC1/8':'bo','N1/60':0,'PC2/4':1},learn:false,clock:[],performance,events:[],els:{}}
 c.go=i=>c.events.push(i);c.$=k=>c.els[k]??={click:()=>c.events.push(k)};c.deck=()=>{}
 vm.runInNewContext(midi,c);return c
}
test('Note On, velocidad cero y Program Change por canal',()=>{let c=setup();for(let m of [[144,60,90],[144,60,0],[145,60,90],[193,4]])c.midi(m);assert.deepEqual(c.events,[0,1])})
test('CC mantenido no dispara blackout dos veces',()=>{let c=setup();for(let v of [0,65,80,127,0,127])c.midi([176,8,v]);assert.deepEqual(c.events,['bo','bo'])})
test('Master continuo y aprendizaje',()=>{let c=setup();for(let v of [0,64,97,127]){c.midi([176,7,v]);assert.equal(c.els.master.value,Math.round(v*100/127))}c.learn=3;c.midi([144,72,120]);c.midi([144,72,80]);assert.deepEqual(c.events,[3])})
test('ArtDMX • cabecera, universo y carga',()=>{let a=Array(512).fill(0);a[511]=222;let b=packet(257,a);assert.equal(b.length,530);assert.equal(b.readUInt16LE(8),20480);assert.equal(b.readUInt16LE(14),257);assert.equal(b.readUInt16BE(16),512);assert.equal(b[529],222);assert.throws(()=>packet(32768,a));assert.throws(()=>packet(1,[]))})
test('Dos puertos pueden mantener el mismo CC sin bloquearse',()=>{
 const c=setup()
 for(let port of ['a','a','b','b'])c.midi([176,8,127],port)
 assert.deepEqual(c.events,['bo','bo'])
})
test('El reloj sigue solo el origen elegido',()=>{
 const c=setup();c.clockPort='b';c.midi([248],'a');c.midi([248],'b');assert.equal(c.clock.length,1)
})
test('QLC+ bloquea disparos hasta habilitar el control',()=>{
 let sent=[]
 const c={socket:{readyState:1,send:x=>sent.push(x)},control:false,remoteWidgets:new Map([['a',{id:32,state:0,actionType:0}]])}
 vm.runInNewContext(src.slice(src.indexOf('function remoteTrigger'),src.indexOf('function arm(')),c)
 c.remoteTrigger('a');assert.equal(sent.length,0);c.control=true;c.remoteTrigger('a');assert.deepEqual(sent,['32|255'])
})
