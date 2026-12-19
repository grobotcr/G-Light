#include "Web.h"

namespace gl
{
using juce::String;

static const char* page = R"HTML(<!doctype html><html lang=es><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<meta name=theme-color content="#101114"><title>G-Light</title>
<style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;background:#101114;color:#eaecef;font:15px system-ui,"Segoe UI",sans-serif;padding-bottom:150px}
header{display:flex;align-items:center;gap:10px;padding:14px 16px;background:#1f2126;border-bottom:1px solid #32353c;position:sticky;top:0;z-index:2}
header b{letter-spacing:2px;font-size:17px}header small{color:#8a919c;margin-left:auto;text-align:right}
h2{font-size:12px;letter-spacing:1.5px;color:#8a919c;margin:18px 16px 8px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(140px,1fr));gap:10px;padding:0 16px}
.cue{position:relative;min-height:74px;border-radius:10px;border:1px solid #44464e;background:#24262c;color:#eaecef;text-align:left;padding:12px 12px 12px 18px;font:600 15px system-ui;overflow:hidden}
.cue i{position:absolute;left:0;top:0;bottom:0;width:6px}
.cue small{display:block;color:#8a919c;font-weight:400;font-size:12px;margin-bottom:4px}
.cue.on{border:2px solid #c8f577;color:#fff}
.show{display:flex;align-items:center;gap:10px;margin:0 16px 8px;padding:12px;border-radius:10px;background:#24262c;border:1px solid #44464e}
.show span{flex:1}.show.on{border-color:#c8f577}
button{font:inherit;color:inherit;cursor:pointer}
.play{border:0;border-radius:8px;background:#3a4030;color:#c8f577;padding:10px 16px;font-weight:700}
footer{position:fixed;left:0;right:0;bottom:0;background:#1f2126;border-top:1px solid #32353c;padding:12px 16px calc(12px + env(safe-area-inset-bottom))}
.row{display:flex;gap:10px;align-items:center}
input[type=range]{flex:1;accent-color:#c8f577;height:34px}
.big{flex:1;padding:16px;border-radius:10px;border:1px solid #44464e;background:#2b2d33;font-weight:700;font-size:16px}
.big.on{background:#3a4030;color:#c8f577;border-color:#c8f577}.stop{background:#4a2424}
#pin{position:fixed;inset:0;background:#101114ee;display:none;align-items:center;justify-content:center;z-index:5}
#pin div{background:#1f2126;padding:22px;border-radius:12px;width:280px}
#pin input{width:100%;font-size:22px;padding:10px;margin:12px 0;border-radius:8px;border:1px solid #44464e;background:#24262c;color:#fff;text-align:center}
#off{display:none;color:#ff5a52;padding:8px 16px}
</style></head><body>
<header><b>&#9698; G-LIGHT</b><small id=now>—</small></header>
<div id=off>Sin conexión con G-Light…</div>
<h2>ESCENAS</h2><div class=grid id=cues></div>
<h2 id=showsTitle>SHOWS</h2><div id=shows></div>
<footer><div class=row><span>Master</span><input type=range id=master min=0 max=100><b id=pct>100%</b></div>
<div class=row style="margin-top:10px"><button class=big id=bo>Blackout</button><button class="big stop" id=stop>&#9632; STOP</button></div></footer>
<div id=pin><div><b>PIN de G-Light</b><input id=pinv type=password inputmode=numeric><button class="big" id=pinok style="width:100%">Entrar</button></div></div>
<script>
let pin=localStorage.getItem('glpin')||'',dragging=false,last=''
const $=x=>document.getElementById(x)
async function call(path,method='POST'){
 const r=await fetch(path+(path.includes('?')?'&':'?')+'pin='+encodeURIComponent(pin),{method})
 if(r.status===401){$('pin').style.display='flex';throw 0}
 return r}
function esc(s){return s.replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'})[c])}
async function poll(){
 try{
  const s=await (await call('/api/state','GET')).json()
  $('off').style.display='none'
  $('now').textContent=(s.playing>=0?'▶ '+s.shows[s.playing]+' · ':'')+(s.active>=0?s.cues[s.active].name:'Manual')+' · '+s.bpm+' BPM'
  const key=JSON.stringify([s.cues,s.shows])
  if(key!==last){last=key
   $('cues').innerHTML=s.cues.map((q,i)=>'<button class=cue data-i='+i+'><i style="background:'+esc(q.color)+'"></i><small>'+String(i+1).padStart(2,'0')+'</small>'+esc(q.name)+'</button>').join('')
   $('shows').innerHTML=s.shows.map((n,i)=>'<div class=show data-i='+i+'><span>'+esc(n)+'</span><button class=play data-s='+i+'></button></div>').join('')
   $('showsTitle').style.display=s.shows.length?'':'none'}
  document.querySelectorAll('.cue').forEach(b=>b.classList.toggle('on',+b.dataset.i===s.active))
  document.querySelectorAll('.show').forEach(d=>{const on=+d.dataset.i===s.playing;d.classList.toggle('on',on);d.querySelector('.play').textContent=on?'■ Detener':'▶ Reproducir'})
  if(!dragging){$('master').value=s.master;$('pct').textContent=s.master+'%'}
  $('bo').classList.toggle('on',s.black)
 }catch(e){if(e!==0)$('off').style.display='block'}
}
$('cues').onclick=e=>{const b=e.target.closest('.cue');if(b)call('/api/go?i='+b.dataset.i).then(poll)}
$('shows').onclick=e=>{const b=e.target.closest('.play');if(b)call('/api/show?i='+b.dataset.s).then(poll)}
$('bo').onclick=()=>call('/api/blackout').then(poll)
$('stop').onclick=()=>call('/api/stop').then(poll)
$('master').oninput=()=>{dragging=true;$('pct').textContent=$('master').value+'%';call('/api/master?v='+$('master').value)}
$('master').onchange=()=>{dragging=false}
$('pinok').onclick=()=>{pin=$('pinv').value;localStorage.setItem('glpin',pin);$('pin').style.display='none';poll()}
poll();setInterval(poll,700)
</script></body></html>)HTML";

String webState (Show& show)
{
    const juce::ScopedLock sl (show.lock);
    auto* o = new juce::DynamicObject();
    juce::Array<juce::var> cues, shows;
    for (auto& q : show.cues)
    {
        auto* c = new juce::DynamicObject();
        c->setProperty ("name", q.name); c->setProperty ("color", q.color);
        cues.add (juce::var (c));
    }
    for (auto& s : show.shows) shows.add (s.name);
    o->setProperty ("cues", cues);
    o->setProperty ("shows", shows);
    o->setProperty ("active", show.active);
    o->setProperty ("playing", show.playing);
    o->setProperty ("master", juce::roundToInt (show.master));
    o->setProperty ("black", show.black);
    o->setProperty ("bpm", juce::roundToInt (show.bpm));
    return juce::JSON::toString (juce::var (o), true);
}

WebServer::WebServer (Show& s) : Thread ("Web"), show (s) {}
WebServer::~WebServer() { stop(); }

bool WebServer::start (int p, const String& pinCode)
{
    stop();
    auto s = std::make_unique<juce::StreamingSocket>();
    if (! s->createListener (p)) return false;
    server = std::move (s);
    listenPort = p;
    pin = pinCode.trim();
    startThread();
    return true;
}

void WebServer::stop()
{
    signalThreadShouldExit();
    if (server) server->close();
    stopThread (3000);
    server.reset();
}

juce::StringArray WebServer::urls() const
{
    juce::StringArray out;
    for (auto& a : juce::IPAddress::getAllAddresses (false))
    {
        auto t = a.toString();
        auto parts = juce::StringArray::fromTokens (t, ".", "");
        if (parts.size() != 4) continue;
        int b0 = parts[0].getIntValue(), b1 = parts[1].getIntValue();
        // Solo direcciones de red local (no multicast 224.x, no 127.x ni 169.254.x)
        bool local = b0 == 10 || (b0 == 172 && b1 >= 16 && b1 <= 31) || (b0 == 192 && b1 == 168);
        if (local) out.add ("http://" + t + ":" + String (listenPort));
    }
    return out;
}

void WebServer::run()
{
    while (! threadShouldExit() && server)
    {
        std::unique_ptr<juce::StreamingSocket> client (server->waitForNextConnection());
        if (client == nullptr || threadShouldExit()) continue;
        serve (*client);
    }
}

static String param (const String& query, const String& key)
{
    for (auto& kv : juce::StringArray::fromTokens (query, "&", ""))
        if (kv.upToFirstOccurrenceOf ("=", false, false) == key)
            return juce::URL::removeEscapeChars (kv.fromFirstOccurrenceOf ("=", false, false));
    return {};
}

String WebServer::handle (const String& method, const String& target, const String& pinHeader, int& status, String& type)
{
    auto path = target.upToFirstOccurrenceOf ("?", false, false);
    auto query = target.fromFirstOccurrenceOf ("?", false, false);
    status = 200;
    type = "application/json";
    if (path == "/" || path == "/index.html") { type = "text/html; charset=utf-8"; return String::fromUTF8 (page); }
    if (! path.startsWith ("/api/")) { status = 404; return "{}"; }
    if (pin.isNotEmpty() && param (query, "pin") != pin && pinHeader != pin) { status = 401; return "{\"error\":\"pin\"}"; }
    if (path == "/api/state") return webState (show);
    if (method != "POST") { status = 405; return "{}"; }
    if (path == "/api/go") show.go (param (query, "i").getIntValue());
    else if (path == "/api/show")
    {
        int i = param (query, "i").getIntValue();
        bool on;
        { const juce::ScopedLock sl (show.lock); on = show.playing == i; }
        if (on) show.stopShow(); else show.play (i);
    }
    else if (path == "/api/master") { const juce::ScopedLock sl (show.lock); show.master = juce::jlimit (0, 100, param (query, "v").getIntValue()); }
    else if (path == "/api/blackout") { const juce::ScopedLock sl (show.lock); show.black = ! show.black; }
    else if (path == "/api/stop") show.stop();
    else { status = 404; return "{}"; }
    if (onAction) onAction();
    return webState (show);
}

void WebServer::serve (juce::StreamingSocket& c)
{
    String head;
    char ch;
    auto deadline = juce::Time::getMillisecondCounterHiRes() + 2000;
    while (! head.endsWith ("\r\n\r\n"))
    {
        if (juce::Time::getMillisecondCounterHiRes() > deadline || head.length() > 8192) return;
        if (c.waitUntilReady (true, 200) != 1) continue;
        if (c.read (&ch, 1, false) != 1) return;
        head += String::charToString ((juce::juce_wchar) (juce::uint8) ch);
    }
    auto first = head.upToFirstOccurrenceOf ("\r\n", false, false);
    auto method = first.upToFirstOccurrenceOf (" ", false, false);
    auto target = first.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
    String pinHeader;
    for (auto& line : juce::StringArray::fromLines (head))
        if (line.startsWithIgnoreCase ("x-pin:")) pinHeader = line.fromFirstOccurrenceOf (":", false, false).trim();
    int status;
    String type;
    auto body = handle (method, target, pinHeader, status, type);
    auto bytes = body.toUTF8();
    auto len = strlen (bytes.getAddress());
    String reason = status == 200 ? "OK" : status == 401 ? "Unauthorized" : status == 404 ? "Not Found" : "Method Not Allowed";
    auto response = "HTTP/1.1 " + String (status) + " " + reason + "\r\nContent-Type: " + type + "\r\nContent-Length: " + String ((int) len)
                  + "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
    c.write (response.toRawUTF8(), (int) response.getNumBytesAsUTF8());
    c.write (bytes.getAddress(), (int) len);
}
}
