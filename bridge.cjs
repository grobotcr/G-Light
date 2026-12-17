const http=require('http'),udp=require('dgram').createSocket('udp4'),fs=require('fs'),crypto=require('crypto'),key=crypto.randomUUID(),port=17861

function packet(u,levels){
if(!Number.isInteger(u)||u<0||u>32767||levels.length!==512||!levels.every(x=>Number.isInteger(x)&&x>=0&&x<=255))throw Error()
let b=Buffer.alloc(530);b.write('Art-Net');b.writeUInt16LE(0x5000,8);b[11]=14;b.writeUInt16LE(u,14);b.writeUInt16BE(512,16);b.set(levels,18);return b}
module.exports=packet
if(require.main===module)http.createServer((req,res)=>{
if(req.headers.host!=='127.0.0.1:'+port)return res.writeHead(403).end()
res.setHeader('X-Frame-Options','DENY');res.setHeader('Cache-Control','no-store')
if(req.url==='/'&&req.method==='GET')return res.writeHead(200,{'Content-Type':'text/html; charset=utf-8'}).end(fs.readFileSync(__dirname+'/G-Light.html','utf8').replace('LOCAL_TOKEN',key))
if(req.url==='/exchange.js')return res.writeHead(200,{'Content-Type':'text/javascript; charset=utf-8'}).end(fs.readFileSync(__dirname+'/exchange.js'))
if(req.url==='/qlc'&&req.headers['x-gl']===key)return fetch('http://127.0.0.1:9999/vc.json',{signal:AbortSignal.timeout(1500)}).then(r=>r.json()).then(data=>res.writeHead(200,{'Content-Type':'application/json'}).end(JSON.stringify(data))).catch(()=>res.writeHead(502).end())
if(!['/capture','/dmx'].includes(req.url)||req.method!='POST'||req.headers['x-gl']!==key||req.headers.origin!=='http://127.0.0.1:'+port)return res.writeHead(403).end()
let raw='';req.on('data',v=>{raw+=v;if(raw.length>50000)req.destroy()});req.on('end',async()=>{try{
if(req.url==='/capture'){const data=await require('./capture.cjs').capture(JSON.parse(raw));return res.writeHead(200,{'Content-Type':'application/json'}).end(JSON.stringify(data))}
let {ip,universes}=JSON.parse(raw),a=ip.split('.').map(Number)
if(a.length!==4||a.join('.')!==ip||a.some(v=>!Number.isInteger(v)||v<0||v>255)||!a[3]||a[3]===255||!(a[0]===10||a[0]===192&&a[1]===168||a[0]===172&&a[1]>=16&&a[1]<=31))throw Error()
let list=Object.entries(universes);if(!list.length||list.length>16)throw Error()
let frames=list.map(([u,l])=>packet(+u,l))
await Promise.all(frames.map(b=>new Promise((ok,fail)=>udp.send(b,6454,ip,e=>e?fail(e):ok()))));res.writeHead(204).end()
}catch{res.writeHead(400).end()}})
}).listen(port,'127.0.0.1',()=>{console.log('G-LIGHT  http://127.0.0.1:'+port);if(process.platform==='win32')require('child_process').spawn('cmd.exe',['/c','start','','http://127.0.0.1:'+port])})
