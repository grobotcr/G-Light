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

String OutputConfig::describe() const
{
    switch (mode)
    {
        case artnet: return "ART-NET " + ip;
        case sacn: return "sACN " + (ip.isEmpty() ? String ("multicast") : ip);
        case usb: return "USB " + port + String::fromUTF8 (" · U") + String (usbUniverse);
        default: return String::fromUTF8 ("Simulación");
    }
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

// ---------------------------------------------------------------- Motor
Engine::Engine (Show& s) : show (s)
{
    juce::Random r;
    for (auto& b : cid) b = (juce::uint8) r.nextInt (256);
    startTimer (25);
}

Engine::~Engine() { stopTimer(); }

void Engine::setOutput (const OutputConfig& c)
{
    const juce::ScopedLock sl (cfgLock);
    cfg = c;
    udp.reset();
    serial.close();
    failures = 0; lastError = {};
    if (c.mode == OutputConfig::artnet || c.mode == OutputConfig::sacn)
    {
        udp = std::make_unique<juce::DatagramSocket> (true);
        udp->bindToPort (0);
    }
    if (c.mode == OutputConfig::usb && ! serial.open (c.port)) { failures = 99; lastError = "No se pudo abrir " + c.port; }
}

OutputConfig Engine::output()
{
    const juce::ScopedLock sl (cfgLock);
    return cfg;
}

String Engine::problem()
{
    const juce::ScopedLock sl (cfgLock);
    return failures > 3 ? lastError : String();
}

void Engine::hiResTimerCallback()
{
    show.tick (Show::clockMs());
    const juce::ScopedLock sl (cfgLock);
    if (cfg.mode != OutputConfig::off) send (show.output());
}

void Engine::send (const Levels& lv)
{
    bool ok = true;
    if (cfg.mode == OutputConfig::artnet && udp)
    {
        for (auto& [u, values] : lv)
        {
            auto p = artnetPacket (u, values, seq);
            if (udp->write (cfg.ip, 6454, p.getData(), (int) p.getSize()) < 0) { ok = false; lastError = "Error de red hacia " + cfg.ip; }
        }
    }
    else if (cfg.mode == OutputConfig::sacn && udp)
    {
        for (auto& [u, values] : lv)
        {
            int un = u + 1;
            auto p = sacnPacket (un, values, seq, cid, "G-Light");
            auto dest = cfg.ip.isNotEmpty() ? cfg.ip : "239.255." + String (un >> 8) + "." + String (un & 255);
            if (udp->write (dest, 5568, p.getData(), (int) p.getSize()) < 0) { ok = false; lastError = "Error de red sACN"; }
        }
    }
    else if (cfg.mode == OutputConfig::usb)
    {
        if (! serial.isOpen())
        {
            auto t = Show::clockMs();
            if (t - lastSerialTry > 2000) { lastSerialTry = t; serial.open (cfg.port); }
        }
        Universe u {};
        if (auto it = lv.find (cfg.usbUniverse); it != lv.end()) u = it->second;
        auto p = enttecProPacket (u);
        if (! serial.isOpen() || ! serial.write (p.getData(), p.getSize())) { ok = false; lastError = "Interfaz USB desconectada (" + cfg.port + ")"; }
    }
    if (ok) { failures = 0; lastError = {}; ++sentFrames; }
    else ++failures;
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
