#include "Net.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <termios.h>
 #include <unistd.h>
#endif

namespace gl
{
using juce::String;

String UniverseIO::describe() const
{
    switch (mode)
    {
        case Out::artnet: return "Art-Net " + ip;
        case Out::sacn: return "sACN " + (ip.isEmpty() ? String ("multicast") : ip);
        case Out::usb: return "USB Pro " + (port.startsWith ("ftdi:") ? port.substring (5) : port);
        case Out::opendmx: return "Open DMX " + (port.startsWith ("ftdi:") ? port.substring (5) : port);
        default: return {};
    }
}

juce::var routingToVar (const Routing& r)
{
    juce::Array<juce::var> a;
    for (auto& x : r)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("u", x.u); o->setProperty ("mode", (int) x.mode); o->setProperty ("ip", x.ip);
        o->setProperty ("port", x.port); o->setProperty ("net", x.net); o->setProperty ("input", x.input);
        a.add (juce::var (o));
    }
    return a;
}

Routing routingFromVar (const juce::var& v)
{
    Routing r;
    if (auto* a = v.getArray())
        for (auto& x : *a)
        {
            UniverseIO io;
            io.u = (int) x["u"]; io.mode = (Out) juce::jlimit (0, 4, (int) x["mode"]);
            io.ip = x["ip"].toString(); io.port = x["port"].toString();
            io.net = x.hasProperty ("net") ? (int) x["net"] : -1; io.input = (bool) x["input"];
            if (io.u >= 0 && io.u < 64) r.push_back (io);
        }
    return r;
}

String routingCheck (const Routing& r)
{
    std::set<String> ports;
    for (auto& x : r)
    {
        auto name = "Universo " + String (x.u + 1) + ": ";
        if (x.mode == Out::artnet && ! validTarget (x.ip)) return name + String::fromUTF8 ("usá una IP privada del nodo (10.x, 2.x, 172.16–31.x o 192.168.x).");
        if (x.mode == Out::sacn && x.ip.isNotEmpty() && ! validTarget (x.ip)) return name + String::fromUTF8 ("la IP de sACN debe ser privada, o dejala vacía para multicast.");
        bool isUsb = x.mode == Out::usb || x.mode == Out::opendmx;
        if (isUsb && (x.port.isEmpty() || x.port.startsWith ("("))) return name + String::fromUTF8 ("elegí la interfaz USB.");
        if (isUsb && ! ports.insert (x.port).second) return name + String::fromUTF8 ("esa interfaz USB ya la usa otro universo.");
        if (x.mode == Out::sacn && (x.netUniverse() < 1 || x.netUniverse() > 63999)) return name + String::fromUTF8 ("universo sACN de 1 a 63999.");
        if (x.mode == Out::artnet && (x.netUniverse() < 0 || x.netUniverse() > 32767)) return name + String::fromUTF8 ("universo Art-Net de 0 a 32767.");
    }
    return {};
}

// ---------------------------------------------------------------- Serie (Enttec DMX USB Pro)
#if JUCE_WINDOWS
bool Serial::open (const String& name)
{
    close();
    auto path = "\\\\.\\" + name;
    HANDLE h = CreateFileW (path.toWideCharPointer(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DCB dcb {};
    dcb.DCBlength = sizeof (dcb);
    GetCommState (h, &dcb);
    dcb.BaudRate = 115200; dcb.ByteSize = 8; dcb.Parity = NOPARITY; dcb.StopBits = ONESTOPBIT;
    SetCommState (h, &dcb);
    COMMTIMEOUTS t {};
    t.WriteTotalTimeoutConstant = 100;
    t.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts (h, &t);
    handle = h;
    return true;
}
void Serial::close() { if (handle) CloseHandle ((HANDLE) handle); handle = nullptr; }
bool Serial::isOpen() const { return handle != nullptr; }
bool Serial::write (const void* d, size_t n)
{
    DWORD w = 0;
    if (handle && WriteFile ((HANDLE) handle, d, (DWORD) n, &w, nullptr) && w == n) return true;
    close();
    return false;
}
juce::StringArray Serial::list()
{
    juce::StringArray out;
    wchar_t buf[512];
    for (int i = 1; i <= 64; ++i)
    {
        auto name = "COM" + String (i);
        if (QueryDosDeviceW (name.toWideCharPointer(), buf, 512)) out.add (name);
    }
    return out;
}
#else
bool Serial::open (const String& name)
{
    close();
    int f = ::open (name.toRawUTF8(), O_RDWR | O_NOCTTY);
    if (f < 0) return false;
    termios t {};
    tcgetattr (f, &t);
    cfmakeraw (&t);
    cfsetospeed (&t, B115200);
    cfsetispeed (&t, B115200);
    tcsetattr (f, TCSANOW, &t);
    fd = f;
    return true;
}
void Serial::close() { if (fd >= 0) ::close (fd); fd = -1; }
bool Serial::isOpen() const { return fd >= 0; }
bool Serial::write (const void* d, size_t n)
{
    if (fd >= 0 && ::write (fd, d, n) == (ssize_t) n) return true;
    close();
    return false;
}
juce::StringArray Serial::list()
{
    juce::StringArray out;
    for (auto& f : juce::File ("/dev").findChildFiles (juce::File::findFiles, false, "*"))
    {
        auto n = f.getFileName();
        if (n.startsWith ("ttyUSB") || n.startsWith ("ttyACM") || n.startsWith ("cu.usbserial")) out.add (f.getFullPathName());
    }
    out.sort (true);
    return out;
}
#endif

// ---------------------------------------------------------------- Entrada Art-Net
InputListener::InputListener (Show& s) : Thread ("Art-Net in"), show (s)
{
    bound = socket.bindToPort (6454);
    if (bound) startThread();
}

InputListener::~InputListener()
{
    signalThreadShouldExit();
    socket.shutdown();
    stopThread (2000);
}

void InputListener::run()
{
    juce::HeapBlock<char> buf (2048);
    while (! threadShouldExit())
    {
        if (socket.waitUntilReady (true, 100) != 1) continue;
        String ip;
        int port = 0;
        int n = socket.read (buf, 2048, false, ip, port);
        int u;
        std::vector<juce::uint8> values;
        if (n <= 0 || ! artnetDecode (buf, (size_t) n, u, values)) continue;
        auto t = Show::clockMs();
        {
            const juce::ScopedLock sl (lock);
            seen[u] = { values, ip, t };
        }
        const juce::ScopedLock sl (show.lock);
        if (show.inputMerge.count (u))
        {
            Universe x {};
            std::copy (values.begin(), values.begin() + (long) juce::jmin<size_t> (512, values.size()), x.begin());
            show.input[u] = x;
            show.inputTime[u] = t;
        }
    }
}

Capture InputListener::capture (const std::map<int, int>& required, int timeoutMs)
{
    Capture r;
    auto t0 = Show::clockMs();
    while (Show::clockMs() - t0 < timeoutMs)
    {
        {
            const juce::ScopedLock sl (lock);
            String source;
            bool all = true;
            for (auto& [u, need] : required)
            {
                auto it = seen.find (u);
                if (it == seen.end() || it->second.time < t0 || (int) it->second.values.size() < need || (source.isNotEmpty() && it->second.source != source)) { all = false; break; }
                source = it->second.source;
            }
            if (all)
            {
                r.source = source;
                for (auto& [u, need] : required) r.frames[u] = seen[u].values;
                return r;
            }
        }
        juce::Thread::sleep (50);
    }
    r.error = String::fromUTF8 ("Faltan datos Art-Net. Revisá universos, direcciones, firewall de Windows y que el otro programa envíe a esta PC.");
    return r;
}

// ---------------------------------------------------------------- Motor
Engine::Engine (Show& s) : show (s)
{
    juce::Random r;
    for (auto& b : cid) b = (juce::uint8) r.nextInt (256);
    startTimer (25);
}

Engine::~Engine()
{
    stopTimer();
    listener.reset();
}

void Engine::setRouting (const Routing& r)
{
    const juce::ScopedLock sl (cfgLock);
    io = r;
    errors.clear(); failures.clear();
    bool net = false, input = false;
    std::set<String> ports;
    for (auto& x : io)
    {
        net = net || x.mode == Out::artnet || x.mode == Out::sacn;
        input = input || x.input;
        if (x.mode == Out::usb || x.mode == Out::opendmx) ports.insert ((x.mode == Out::usb ? "pro|" : "open|") + x.port);
    }
    if (net && ! udp) { udp = std::make_unique<juce::DatagramSocket> (true); udp->bindToPort (0); }
    if (! net) udp.reset();
    for (auto it = usb.begin(); it != usb.end();)
        it = ports.count (it->first) ? std::next (it) : usb.erase (it);
    for (auto& p : ports)
        if (! usb.count (p)) usb[p] = std::make_unique<UsbDmx> (p.fromFirstOccurrenceOf ("|", false, false), p.startsWith ("pro|"));
    {
        const juce::ScopedLock sl2 (show.lock);
        show.inputMerge.clear();
        for (auto& x : io) if (x.input) show.inputMerge.insert (x.u);
    }
    if (input && ! listener) listener = std::make_unique<InputListener> (show);
    if (! input) listener.reset();
    if (input && listener && ! listener->ok()) { errors[-1] = String::fromUTF8 ("Entrada Art-Net: el puerto UDP 6454 está ocupado"); failures[-1] = 99; }
}

Routing Engine::routing()
{
    const juce::ScopedLock sl (cfgLock);
    return io;
}

bool Engine::emitting()
{
    const juce::ScopedLock sl (cfgLock);
    for (auto& x : io) if (x.mode != Out::off) return true;
    return false;
}

bool Engine::listening()
{
    const juce::ScopedLock sl (cfgLock);
    return listener && listener->ok();
}

String Engine::problem()
{
    const juce::ScopedLock sl (cfgLock);
    for (auto& [u, n] : failures)
        if (n > 3 && errors[u].isNotEmpty()) return errors[u];
    return {};
}

String Engine::status (int u)
{
    const juce::ScopedLock sl (cfgLock);
    for (auto& x : io)
        if (x.u == u)
        {
            if (failures[u] > 3) return String::fromUTF8 ("⚠ ") + errors[u];
            String t = x.mode != Out::off ? String::fromUTF8 ("● ") + x.describe() + " U" + String (x.netUniverse()) : String();
            if (x.mode == Out::usb || x.mode == Out::opendmx)
                if (auto it = usb.find ((x.mode == Out::usb ? "pro|" : "open|") + x.port); it != usb.end())
                    t = it->second->ok() ? String::fromUTF8 ("● ") + x.describe() + String::fromUTF8 (" · ") + it->second->stats()
                                         : String::fromUTF8 ("⚠ ") + it->second->error();
            if (x.input) t << (t.isEmpty() ? "" : String::fromUTF8 (" · ")) << (listener && listener->ok() ? "entrada activa" : String::fromUTF8 ("⚠ entrada sin puerto 6454"));
            return t;
        }
    return {};
}

String Engine::summary()
{
    const juce::ScopedLock sl (cfgLock);
    juce::StringArray parts;
    for (auto& x : io) if (x.mode != Out::off) parts.add ("U" + String (x.u + 1) + " " + x.describe());
    if (parts.size() > 2) return String (parts.size()) + " universos en salida";
    return parts.joinIntoString (String::fromUTF8 (" · "));
}

Capture Engine::capture (const std::map<int, int>& required, int timeoutMs)
{
    InputListener* l = nullptr;
    {
        const juce::ScopedLock sl (cfgLock);
        if (listener && listener->ok()) l = listener.get();
    }
    return l ? l->capture (required, timeoutMs) : gl::capture (required, timeoutMs);
}

void Engine::hiResTimerCallback()
{
    show.tick (Show::clockMs());
    const juce::ScopedLock sl (cfgLock);
    bool any = false;
    for (auto& x : io) any = any || x.mode != Out::off;
    if (any) send (show.output());
}

void Engine::send (const Levels& lv)
{
    for (auto& x : io)
    {
        if (x.mode == Out::off) continue;
        Universe values {};
        if (auto it = lv.find (x.u); it != lv.end()) values = it->second;
        bool ok = true;
        String err;
        if (x.mode == Out::artnet && udp)
        {
            auto p = artnetPacket (x.netUniverse(), values, seq);
            if (udp->write (x.ip, 6454, p.getData(), (int) p.getSize()) < 0) { ok = false; err = "Error de red hacia " + x.ip; }
        }
        else if (x.mode == Out::sacn && udp)
        {
            int un = x.netUniverse();
            auto p = sacnPacket (un, values, seq, cid, "G-Light");
            auto dest = x.ip.isNotEmpty() ? x.ip : "239.255." + String (un >> 8) + "." + String (un & 255);
            if (udp->write (dest, 5568, p.getData(), (int) p.getSize()) < 0) { ok = false; err = "Error de red sACN"; }
        }
        else if (x.mode == Out::usb || x.mode == Out::opendmx)
        {
            auto it = usb.find ((x.mode == Out::usb ? "pro|" : "open|") + x.port);
            if (it != usb.end())
            {
                it->second->setData (values);
                if (! it->second->ok()) { ok = false; err = it->second->error(); }
            }
        }
        if (ok) { failures[x.u] = 0; errors[x.u] = {}; }
        else { ++failures[x.u]; errors[x.u] = "U" + String (x.u + 1) + ": " + err; }
    }
    ++sentFrames;
    if (++seq == 0) seq = 1;
}

// ---------------------------------------------------------------- Captura
Capture capture (const std::map<int, int>& required, int timeoutMs)
{
    Capture r;
    juce::DatagramSocket s (false);
    if (! s.bindToPort (6454))
    {
        r.error = String::fromUTF8 ("El puerto UDP 6454 está ocupado por otro programa (QLC+, Lightkey…). Cerralo o desactivá su entrada Art-Net y probá de nuevo.");
        return r;
    }
    auto deadline = juce::Time::getMillisecondCounterHiRes() + timeoutMs;
    juce::HeapBlock<char> buf (2048);
    while (juce::Time::getMillisecondCounterHiRes() < deadline)
    {
        if (s.waitUntilReady (true, 100) != 1) continue;
        String ip;
        int port = 0;
        int n = s.read (buf, 2048, false, ip, port);
        if (n <= 0) continue;
        int u;
        std::vector<juce::uint8> values;
        if (! artnetDecode (buf, (size_t) n, u, values)) continue;
        auto need = required.find (u);
        if (need == required.end() || (int) values.size() < need->second) continue;
        if (r.source.isNotEmpty() && r.source != ip) continue;
        r.source = ip;
        r.frames[u] = values;
        bool all = true;
        for (auto& [k, v] : required) all = all && r.frames.count (k);
        if (all) return r;
    }
    r.error = String::fromUTF8 ("Faltan datos Art-Net. Revisá universos, direcciones, firewall de Windows y que el otro programa envíe a esta PC.");
    return r;
}

// ---------------------------------------------------------------- HTTP / WebSocket
static bool readSome (juce::StreamingSocket& s, juce::MemoryOutputStream& out, double deadline)
{
    char buf[4096];
    while (juce::Time::getMillisecondCounterHiRes() < deadline)
    {
        int ready = s.waitUntilReady (true, 50);
        if (ready < 0) return false;
        if (ready == 0) continue;
        int n = s.read (buf, sizeof (buf), false);
        if (n <= 0) return false;
        out.write (buf, (size_t) n);
        return true;
    }
    return false;
}

String httpGet (const String& host, int port, const String& path, int timeoutMs)
{
    juce::StreamingSocket s;
    if (! s.connect (host, port, timeoutMs)) return {};
    auto req = "GET " + path + " HTTP/1.1\r\nHost: " + host + ":" + String (port) + "\r\nConnection: close\r\n\r\n";
    s.write (req.toRawUTF8(), (int) req.getNumBytesAsUTF8());
    juce::MemoryOutputStream out;
    auto deadline = juce::Time::getMillisecondCounterHiRes() + timeoutMs;
    while (readSome (s, out, deadline)) {}
    auto all = out.toString();
    auto split = all.indexOf ("\r\n\r\n");
    if (split < 0 || ! all.startsWith ("HTTP/1.") || all.substring (9, 12) != "200") return {};
    auto head = all.substring (0, split).toLowerCase();
    auto body = all.substring (split + 4);
    if (head.contains ("transfer-encoding: chunked"))
    {
        String decoded;
        int pos = 0;
        while (pos < body.length())
        {
            auto line = body.indexOf (pos, "\r\n");
            if (line < 0) break;
            int size = body.substring (pos, line).trim().getHexValue32();
            if (size <= 0) break;
            decoded << body.substring (line + 2, line + 2 + size);
            pos = line + 2 + size + 2;
        }
        body = decoded;
    }
    return body;
}

bool WebSocket::connect (const String& host, int port, const String& path, int timeoutMs)
{
    if (! socket.connect (host, port, timeoutMs)) return false;
    juce::MemoryBlock nonce (16);
    juce::Random().fillBitsRandomly (nonce.getData(), 16);
    auto req = "GET " + path + " HTTP/1.1\r\nHost: " + host + ":" + String (port)
             + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + nonce.toBase64Encoding()
             + "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    socket.write (req.toRawUTF8(), (int) req.getNumBytesAsUTF8());
    String head;
    char c;
    while (! head.endsWith ("\r\n\r\n"))
    {
        if (! readExact (&c, 1, timeoutMs) || head.length() > 8192) { close(); return false; }
        head += String::charToString ((juce::juce_wchar) (juce::uint8) c);
    }
    if (! head.startsWith ("HTTP/1.1 101")) { close(); return false; }
    return true;
}

bool WebSocket::readExact (void* dest, int n, int timeoutMs)
{
    auto* p = static_cast<char*> (dest);
    int got = 0;
    auto deadline = juce::Time::getMillisecondCounterHiRes() + timeoutMs;
    while (got < n)
    {
        auto left = (int) (deadline - juce::Time::getMillisecondCounterHiRes());
        if (left <= 0) return false;
        int r = socket.waitUntilReady (true, left);
        if (r <= 0) return false;
        int k = socket.read (p + got, n - got, false);
        if (k <= 0) return false;
        got += k;
    }
    return true;
}

bool WebSocket::sendFrame (int opcode, const void* data, size_t n)
{
    const juce::ScopedLock sl (writeLock);
    juce::MemoryOutputStream f;
    f.writeByte ((char) (0x80 | opcode));
    if (n < 126) f.writeByte ((char) (0x80 | n));
    else if (n < 65536) { f.writeByte ((char) (0x80 | 126)); f.writeByte ((char) (n >> 8)); f.writeByte ((char) (n & 255)); }
    else { f.writeByte ((char) (0x80 | 127)); for (int i = 7; i >= 0; --i) f.writeByte ((char) (((juce::uint64) n >> (8 * i)) & 255)); }
    juce::uint8 mask[4];
    juce::Random().fillBitsRandomly (mask, 4);
    f.write (mask, 4);
    auto* d = static_cast<const juce::uint8*> (data);
    for (size_t i = 0; i < n; ++i) f.writeByte ((char) (d[i] ^ mask[i % 4]));
    return socket.write (f.getData(), (int) f.getDataSize()) == (int) f.getDataSize();
}

bool WebSocket::sendText (const String& s) { return socket.isConnected() && sendFrame (1, s.toRawUTF8(), s.getNumBytesAsUTF8()); }

int WebSocket::readText (String& out, int timeoutMs)
{
    int ready = socket.waitUntilReady (true, timeoutMs);
    if (ready < 0) return -1;
    if (ready == 0) return 0;
    juce::uint8 h[2];
    if (! readExact (h, 2, 2000)) return -1;
    int opcode = h[0] & 15;
    juce::uint64 len = h[1] & 127;
    if (len == 126) { juce::uint8 e[2]; if (! readExact (e, 2, 2000)) return -1; len = (juce::uint64) ((e[0] << 8) | e[1]); }
    else if (len == 127) { juce::uint8 e[8]; if (! readExact (e, 8, 2000)) return -1; len = 0; for (auto b : e) len = (len << 8) | b; }
    juce::uint8 mask[4] {};
    bool masked = h[1] & 0x80;
    if (masked && ! readExact (mask, 4, 2000)) return -1;
    if (len > (1 << 22)) return -1;
    juce::MemoryBlock payload ((size_t) len);
    if (len && ! readExact (payload.getData(), (int) len, 4000)) return -1;
    if (masked) for (size_t i = 0; i < len; ++i) payload[i] = (char) (payload[i] ^ mask[i % 4]);
    if (opcode == 8) return -1;
    if (opcode == 9) { sendFrame (10, payload.getData(), payload.getSize()); return 0; }
    if (opcode != 1) return 0;
    out = String::fromUTF8 ((const char*) payload.getData(), (int) payload.getSize());
    return 1;
}

void WebSocket::close() { socket.close(); }

static String jsonScalar (const juce::var& v)
{
    if (v.isVoid() || v.isUndefined()) return "null";
    return juce::JSON::toString (v, true);
}

std::vector<QlcWidget> parseVc (const juce::var& data)
{
    std::vector<QlcWidget> out;
    std::function<void (const juce::var&, bool)> walk = [&] (const juce::var& w, bool disabled) {
        disabled = disabled || (bool) w["disabled"];
        auto at = w["actionType"], id = w["id"];
        if ((at.isInt() || at.isInt64()) && (int) at != 1 && (id.isInt() || id.isInt64()))
        {
            QlcWidget q;
            q.id = (int) id; q.actionType = (int) at; q.caption = w["caption"].toString();
            q.state = (int) w["state"]; q.disabled = disabled;
            q.key = "qlc:[" + String (q.id) + "," + jsonScalar (w["functionId"]) + "," + String (q.actionType) + "," + jsonScalar (w["caption"]) + "]";
            out.push_back (q);
        }
        if (auto* c = w["children"].getArray()) for (auto& x : *c) walk (x, disabled);
    };
    if (auto* pages = data["pages"].getArray()) for (auto& p : *pages) walk (p, false);
    return out;
}

String qlcCommand (const QlcWidget& w)
{
    bool release = w.on() && (w.actionType == 0 || w.actionType == 2);
    return String (w.id) + "|" + (release ? "0" : "255");
}
}
