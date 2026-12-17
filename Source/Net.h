// Salidas DMX (Art-Net, sACN, Enttec USB Pro), captura Art-Net y cliente QLC+.
#pragma once
#include "Show.h"
#include "Usb.h"
#include <atomic>

namespace gl
{
enum class Out { off = 0, artnet, sacn, usb, opendmx };   // usb = Enttec Pro, opendmx = FTDI/Open DMX

// Configuración de entrada/salida de un universo (página Entradas/Salidas)
struct UniverseIO
{
    int u = 0;
    Out mode = Out::off;
    juce::String ip;          // Art-Net / sACN unicast (vacío en sACN = multicast)
    juce::String port;        // COM3, /dev/ttyUSB0…
    int net = -1;             // universo en la red; -1 = automático (Art-Net = u, sACN = u + 1)
    bool input = false;       // mezclar Art-Net entrante (HTP)
    int netUniverse() const { return net >= 0 ? net : (mode == Out::sacn ? u + 1 : u); }
    juce::String describe() const;
};
using Routing = std::vector<UniverseIO>;
juce::var routingToVar (const Routing&);
Routing routingFromVar (const juce::var&);
juce::String routingCheck (const Routing&);   // vacío si es válida

class Serial
{
public:
    ~Serial() { close(); }
    bool open (const juce::String& name);
    void close();
    bool isOpen() const;
    bool write (const void*, size_t);
    static juce::StringArray list();
private:
#if JUCE_WINDOWS
    void* handle = nullptr;
#else
    int fd = -1;
#endif
};

struct Capture { juce::String source, error; std::map<int, std::vector<juce::uint8>> frames; };

// Escucha Art-Net (UDP 6454) para la entrada mezclada y para capturar escenas.
class InputListener : private juce::Thread
{
public:
    explicit InputListener (Show&);
    ~InputListener() override;
    bool ok() const { return bound; }
    Capture capture (const std::map<int, int>& required, int timeoutMs);
private:
    void run() override;
    Show& show;
    juce::DatagramSocket socket { false };
    bool bound = false;
    juce::CriticalSection lock;
    struct Seen { std::vector<juce::uint8> values; juce::String source; double time = 0; };
    std::map<int, Seen> seen;
};

// Calcula el show y emite a ritmo fijo (40 Hz) en su propio hilo, aunque la ventana esté minimizada.
class Engine : private juce::HighResolutionTimer
{
public:
    explicit Engine (Show&);
    ~Engine() override;
    void setRouting (const Routing&);
    Routing routing();
    bool emitting();
    juce::String problem();       // vacío si las salidas están sanas
    juce::String summary();
    juce::String status (int u);
    Capture capture (const std::map<int, int>& required, int timeoutMs = 5000);
    bool listening();
    std::atomic<int> sentFrames { 0 };
private:
    void hiResTimerCallback() override;
    void send (const Levels&);
    Show& show;
    juce::CriticalSection cfgLock;
    Routing io;
    std::unique_ptr<juce::DatagramSocket> udp;
    std::map<juce::String, std::unique_ptr<UsbDmx>> usb;   // clave: modo + puerto
    std::unique_ptr<InputListener> listener;
    juce::uint8 seq = 1, cid[16] {};
    std::map<int, juce::String> errors;
    std::map<int, int> failures;
};

Capture capture (const std::map<int, int>& required, int timeoutMs = 5000);

// Mínimo HTTP y WebSocket para el servidor web local de QLC+.
juce::String httpGet (const juce::String& host, int port, const juce::String& path, int timeoutMs);

class WebSocket
{
public:
    bool connect (const juce::String& host, int port, const juce::String& path, int timeoutMs);
    bool sendText (const juce::String&);
    int readText (juce::String& out, int timeoutMs);   // 1 texto, 0 tiempo agotado, -1 cerrado
    void close();
private:
    bool sendFrame (int opcode, const void*, size_t);
    bool readExact (void*, int, int timeoutMs);
    juce::StreamingSocket socket;
    juce::CriticalSection writeLock;
};

struct QlcWidget
{
    juce::String key, caption;
    int id = 0, actionType = 0, state = 0;
    bool disabled = false;
    bool on() const { return state == 2 || state == 255; }
};
std::vector<QlcWidget> parseVc (const juce::var&);
juce::String qlcCommand (const QlcWidget&);
}
