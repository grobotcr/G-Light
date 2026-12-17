const dgram=require('node:dgram')
function decode(b){
 if(b.length<20||b.toString('latin1',0,8)!=='Art-Net\0'||b.readUInt16LE(8)!==0x5000||b.readUInt16BE(10)<14)return
 const length=b.readUInt16BE(16)
 if(length<2||length>512||length%2||b.length!==18+length)return
 return {u:b.readUInt16LE(14),values:[...b.subarray(18)]}
}
module.exports={decode,capture}
function capture(required){
 return new Promise((resolve,reject)=>{
  const socket=dgram.createSocket('udp4'),frames={}
  let source,done=false
  const timer=setTimeout(()=>finish(Error('timeout')),5000)
  function finish(error){
   if(done)return
   done=true;clearTimeout(timer);socket.close()
   if(error)reject(error)
   else resolve({source,frames})
  }
  socket.on('error',finish)
  socket.on('message',(b,r)=>{
   const packet=decode(b)
   if(!packet||!Object.hasOwn(required,packet.u)||packet.values.length<required[packet.u])return
   if(source&&source!==r.address)return
   source=r.address;frames[packet.u]=packet.values
   if(Object.keys(required).every(k=>frames[k]))finish()
  })
  socket.bind(6454)
 })
}
