// Interfaces DMX por USB: Enttec DMX USB Pro y Open DMX (FTDI FT232R y clones).
// En Windows usa el controlador FTDI (ftd2xx.dll, el mismo que usa QLC+) y, si no está,
// el puerto COM virtual.
#pragma once
#include "Core.h"
#include <atomic>

namespace gl
{
struct UsbInterface
{
    juce::String key;     // "ftdi:<serie>" o el nombre del puerto COM
    juce::String label;   // lo que ve el usuario
    bool pro = false;     // true = protocolo Enttec Pro; false = Open DMX
};

// Busca interfaces conectadas. Las FTDI se reconocen por el controlador D2XX;
// los puertos COM sueltos se listan como opción manual.
std::vector<UsbInterface> findUsbInterfaces();

// ¿Parece una interfaz DMX (FTDI o Enttec) y no un puerto serie cualquiera?
bool looksDmx (const juce::String& key);

// Trama Open DMX: código de inicio 0 + 512 canales.
juce::MemoryBlock openDmxFrame (const Universe&);

// Envía un universo en su propio hilo, a ritmo constante (Open DMX necesita la PC
// para generar el break de cada trama).
class UsbDmx : private juce::Thread
{
public:
    UsbDmx (const juce::String& key, bool pro);
    ~UsbDmx() override;
    void setData (const Universe&);
    bool ok() const { return healthy; }
    juce::String error() const;
    juce::String stats() const;
private:
    void run() override;
    bool open();
    void close();
    bool sendFrame (const Universe&);
    void waitDrained (double deadlineMs);
    std::atomic<double> fps { 0 };
    std::atomic<int> errors { 0 };
    juce::String key;
    bool pro;
    juce::CriticalSection lock;
    Universe data {};
    std::atomic<bool> healthy { false };
    juce::String lastError;
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
