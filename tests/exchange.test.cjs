const {test}=require('node:test'),assert=require('node:assert/strict'),vm=require('node:vm')
const packet=require('../bridge.cjs'),{decode,capture}=require('../capture.cjs')
const src=require('node:fs').readFileSync(__dirname+'/../exchange.js','utf8')
const ctx={clamp:Math.round,validate:()=>{}}
vm.runInNewContext(src.slice(0,src.indexOf('function download')),ctx)
test('reject truncated ArtDMX',()=>{
 const b=packet(2,Array(512).fill(43))
 assert.equal(decode(b).values[511],43)
 assert.equal(decode(b.subarray(0,511)),undefined)
})
test('absolute show timing, interpolation, end and loop',()=>{
 const q={frames:[[[100]],[[200]]],times:[0,200],end:400,fades:[0,100]}
 assert.equal(ctx.timeline(q,250,[[0]])[0][0],150)
 assert.equal(ctx.timeline(q,400,[[0]])[0][0],0)
 q.loop=true
 assert.equal(ctx.timeline(q,410,[[0]])[0][0],100)
})
test('invalid channel values fail before project replacement',()=>{
 assert.throws(()=>ctx.checkBank({rig:[{ch:['D']}],cues:[{name:'A',frames:[[[256]]],beats:1,fade:0,color:'#ffffff'}]}))
})
test('receive two actual UDP universes from localhost',async()=>{
 const socket=require('node:dgram').createSocket('udp4')
 try{
  const result=capture({0:512,4:5})
  for(const u of [0,4])socket.send(packet(u,Array(512).fill(u)),6454,'127.0.0.1')
  assert.equal((await result).frames[4][4],4)
 }finally{socket.close()}
})
