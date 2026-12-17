// Salidas DMX (Art-Net, sACN, Enttec USB Pro), captura Art-Net y cliente QLC+.
#pragma once
#include "Show.h"
#include <atomic>

namespace gl
{
struct OutputConfig
{
    enum Mode { off = 0, artnet, sacn, usb };
    Mode mode = off;
    juce::String ip;          // Art-Net unicast o sACN unicast (vacío = multicast)
    juce::String port;        // COM3, /dev/ttyUSB0…
    int usbUniverse = 0;
    juce::String describe() const;
};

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

// Calcula el show y emite a ritmo fijo (40 Hz) en su propio hilo, aunque la ventana esté minimizada.
class Engine : private juce::HighResolutionTimer
{
public:
    explicit Engine (Show&);
    ~Engine() override;
    void setOutput (const OutputConfig&);
    OutputConfig output();
    bool emitting() { return output().mode != OutputConfig::off; }
    juce::String problem();       // vacío si la salida está sana
    std::atomic<int> sentFrames { 0 };
private:
    void hiResTimerCallback() override;
    void send (const Levels&);
    Show& show;
    juce::CriticalSection cfgLock;
    OutputConfig cfg;
    std::unique_ptr<juce::DatagramSocket> udp;
    Serial serial;
    juce::uint8 seq = 1, cid[16] {};
    juce::String lastError;
    int failures = 0;
    double lastSerialTry = 0;
};

struct Capture { juce::String source, error; std::map<int, std::vector<juce::uint8>> frames; };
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
