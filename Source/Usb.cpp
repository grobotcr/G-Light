#include "Usb.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <mmsystem.h>
 #pragma comment(lib, "winmm.lib")
#else
 #include <cerrno>
 #include <fcntl.h>
 #include <sys/ioctl.h>
 #include <termios.h>
 #include <unistd.h>
 #if JUCE_MAC
  #include <IOKit/serial/ioss.h>
 #endif
#endif

namespace gl
{
using juce::String;

juce::MemoryBlock openDmxFrame (const Universe& u)
{
    juce::MemoryBlock m (513, true);
    memcpy (static_cast<char*> (m.getData()) + 1, u.data(), 512);
    return m;
}

static void spinMicros (int us)
{
    auto start = juce::Time::getHighResolutionTicks();
    auto ticks = juce::Time::secondsToHighResolutionTicks (us / 1.0e6);
    while (juce::Time::getHighResolutionTicks() - start < ticks) {}
}

#if JUCE_WINDOWS
// ---------------------------------------------------------------- Controlador FTDI (D2XX), cargado al vuelo
namespace d2xx
{
using HANDLE_ = void*;
using STATUS = ULONG;
struct Api
{
    juce::DynamicLibrary lib;
    bool loaded = false;
    STATUS (WINAPI* createList) (DWORD*) = nullptr;
    STATUS (WINAPI* detail) (DWORD, DWORD*, DWORD*, DWORD*, DWORD*, LPVOID, LPVOID, HANDLE_*) = nullptr;
    STATUS (WINAPI* openEx) (PVOID, DWORD, HANDLE_*) = nullptr;
    STATUS (WINAPI* close) (HANDLE_) = nullptr;
    STATUS (WINAPI* reset) (HANDLE_) = nullptr;
    STATUS (WINAPI* baud) (HANDLE_, ULONG) = nullptr;
    STATUS (WINAPI* chars) (HANDLE_, UCHAR, UCHAR, UCHAR) = nullptr;
    STATUS (WINAPI* flow) (HANDLE_, USHORT, UCHAR, UCHAR) = nullptr;
    STATUS (WINAPI* clrRts) (HANDLE_) = nullptr;
    STATUS (WINAPI* purge) (HANDLE_, ULONG) = nullptr;
    STATUS (WINAPI* breakOn) (HANDLE_) = nullptr;
    STATUS (WINAPI* breakOff) (HANDLE_) = nullptr;
    STATUS (WINAPI* write) (HANDLE_, LPVOID, DWORD, DWORD*) = nullptr;
    STATUS (WINAPI* latency) (HANDLE_, UCHAR) = nullptr;
    STATUS (WINAPI* timeouts) (HANDLE_, ULONG, ULONG) = nullptr;
    STATUS (WINAPI* status) (HANDLE_, DWORD*, DWORD*, DWORD*) = nullptr;

    Api()
    {
        if (! lib.open ("ftd2xx.dll") && ! lib.open ("ftd2xx64.dll")) return;
        auto get = [this] (auto& fn, const char* name) { fn = reinterpret_cast<std::remove_reference_t<decltype (fn)>> (lib.getFunction (name)); return fn != nullptr; };
        loaded = get (createList, "FT_CreateDeviceInfoList") && get (detail, "FT_GetDeviceInfoDetail") && get (openEx, "FT_OpenEx")
              && get (close, "FT_Close") && get (reset, "FT_ResetDevice") && get (baud, "FT_SetBaudRate")
              && get (chars, "FT_SetDataCharacteristics") && get (flow, "FT_SetFlowControl") && get (clrRts, "FT_ClrRts")
              && get (purge, "FT_Purge") && get (breakOn, "FT_SetBreakOn") && get (breakOff, "FT_SetBreakOff")
              && get (write, "FT_Write") && get (latency, "FT_SetLatencyTimer") && get (timeouts, "FT_SetTimeouts") && get (status, "FT_GetStatus");
    }
};

static Api& api()
{
    static Api a;
    return a;
}
}
#endif

static bool looksPro (const String& description)
{
    auto d = description.toUpperCase();
    return d.contains ("PRO") && ! d.contains ("OPEN");
}

bool looksDmx (const String& key)
{
    return key.startsWith ("ftdi:") || key.containsIgnoreCase ("ftdi") || key.contains ("usbserial") || key.containsIgnoreCase ("dmx");
}

#if ! JUCE_WINDOWS
bool setSerialSpeed (int fd, int baud, bool lowLatency);   // SerialLinux.cpp / abajo en Mac
#endif
#if JUCE_MAC
bool setSerialSpeed (int fd, int baud, bool)
{
    speed_t s = (speed_t) baud;
    return ioctl (fd, IOSSIOSPEED, &s) == 0;
}
#endif

std::vector<UsbInterface> findUsbInterfaces()
{
    std::vector<UsbInterface> out;
#if JUCE_WINDOWS
    auto& a = d2xx::api();
    if (a.loaded)
    {
        DWORD n = 0;
        if (a.createList (&n) == 0)
            for (DWORD i = 0; i < n && i < 32; ++i)
            {
                DWORD flags = 0, type = 0, id = 0, loc = 0;
                char serial[64] {}, desc[128] {};
                d2xx::HANDLE_ h = nullptr;
                if (a.detail (i, &flags, &type, &id, &loc, serial, desc, &h) != 0) continue;
                String s (serial), d (desc);
                if (s.isEmpty()) continue;
                bool busy = (flags & 1) != 0;   // FT_FLAGS_OPENED: otro programa la tiene abierta
                UsbInterface u;
                u.key = "ftdi:" + s;
                u.pro = looksPro (d);
                u.label = (d.isNotEmpty() ? d : String ("FTDI")) + " (S/N " + s + ")" + (busy ? String::fromUTF8 (" · en uso por otro programa") : String());
                out.push_back (u);
            }
    }
    wchar_t buf[512];
    for (int i = 1; i <= 64; ++i)
    {
        auto name = "COM" + String (i);
        if (QueryDosDeviceW (name.toWideCharPointer(), buf, 512))
            out.push_back ({ name, name + String::fromUTF8 (" (puerto COM)"), false });
    }
#elif JUCE_MAC
    // macOS trae el controlador FTDI: la interfaz aparece como /dev/cu.usbserial-<serie>
    for (auto& f : juce::File ("/dev").findChildFiles (juce::File::findFiles, false, "cu.*"))
    {
        auto n = f.getFileName();
        if (n.startsWith ("cu.usbserial"))
        {
            auto serial = n.fromFirstOccurrenceOf ("-", false, false);
            out.push_back ({ f.getFullPathName(), "FTDI" + (serial.isNotEmpty() ? " (S/N " + serial + ")" : String()), false });
        }
        else if (n.startsWith ("cu.usbmodem"))
            out.push_back ({ f.getFullPathName(), n + String::fromUTF8 (" (puerto serie)"), false });
    }
#else
    // Linux: /dev/serial/by-id da un nombre estable con fabricante, modelo y número de serie
    juce::StringArray seen;
    for (auto& f : juce::File ("/dev/serial/by-id").findChildFiles (juce::File::findFiles, false, "*"))
    {
        auto n = f.getFileName();                               // usb-FTDI_FT232R_USB_UART_ABA2N6N6-if00-port0
        auto real = f.getLinkedTarget().getFullPathName();
        seen.add (real);
        auto body = n.fromFirstOccurrenceOf ("usb-", false, false).upToLastOccurrenceOf ("-if", false, false);
        auto serial = body.fromLastOccurrenceOf ("_", false, false);
        auto model = body.upToLastOccurrenceOf ("_", false, false).replaceCharacter ('_', ' ');
        if (model.startsWith ("FTDI ")) model = model.substring (5);
        UsbInterface u;
        u.key = f.getFullPathName();
        u.pro = looksPro (model);
        u.label = (model.isNotEmpty() ? model : n) + (serial.isNotEmpty() ? " (S/N " + serial + ")" : String())
                + String::fromUTF8 (" · ") + juce::File (real).getFileName();
        out.push_back (u);
    }
    for (auto& f : juce::File ("/dev").findChildFiles (juce::File::findFiles, false, "tty*"))
    {
        auto n = f.getFileName();
        if ((n.startsWith ("ttyUSB") || n.startsWith ("ttyACM")) && ! seen.contains (f.getFullPathName()))
            out.push_back ({ f.getFullPathName(), n + String::fromUTF8 (" (puerto serie)"), false });
    }
#endif
    return out;
}

// ---------------------------------------------------------------- Envío
struct UsbDmx::Impl
{
#if JUCE_WINDOWS
    d2xx::HANDLE_ ft = nullptr;
    HANDLE com = INVALID_HANDLE_VALUE;
#else
    int fd = -1;
#endif
};

UsbDmx::UsbDmx (const String& k, bool isPro) : Thread ("DMX USB"), key (k), pro (isPro), impl (std::make_unique<Impl>())
{
    startThread (juce::Thread::Priority::high);
}

UsbDmx::~UsbDmx()
{
    signalThreadShouldExit();
    stopThread (3000);
    close();
}

void UsbDmx::setData (const Universe& u)
{
    const juce::ScopedLock sl (lock);
    data = u;
}

String UsbDmx::error() const
{
    return healthy ? String() : (lastError.isNotEmpty() ? lastError : String::fromUTF8 ("Interfaz USB desconectada"));
}

bool UsbDmx::open()
{
    close();
#if JUCE_WINDOWS
    if (key.startsWith ("ftdi:"))
    {
        auto& a = d2xx::api();
        if (! a.loaded) { lastError = String::fromUTF8 ("Falta el controlador FTDI (ftd2xx.dll)"); return false; }
        auto serial = key.substring (5).toStdString();
        if (a.openEx ((PVOID) serial.c_str(), 1 /* por número de serie */, &impl->ft) != 0 || impl->ft == nullptr)
        {
            impl->ft = nullptr;
            lastError = String::fromUTF8 ("No se pudo abrir la interfaz. ¿Está abierta en QLC+ u otro programa?");
            return false;
        }
        a.reset (impl->ft);
        a.baud (impl->ft, 250000);
        a.chars (impl->ft, 8, 2, 0);          // 8 bits, 2 de parada, sin paridad (DMX)
        a.flow (impl->ft, 0, 0, 0);
        a.clrRts (impl->ft);
        a.latency (impl->ft, 2);
        a.timeouts (impl->ft, 100, 100);
        a.purge (impl->ft, 1 | 2);
        return true;
    }
    auto path = "\\\\.\\" + key;
    impl->com = CreateFileW (path.toWideCharPointer(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (impl->com == INVALID_HANDLE_VALUE) { lastError = "No se pudo abrir " + key; return false; }
    DCB dcb {};
    dcb.DCBlength = sizeof (dcb);
    GetCommState (impl->com, &dcb);
    dcb.BaudRate = pro ? 115200 : 250000;
    dcb.ByteSize = 8; dcb.Parity = NOPARITY; dcb.StopBits = pro ? ONESTOPBIT : TWOSTOPBITS;
    dcb.fOutxCtsFlow = FALSE; dcb.fRtsControl = RTS_CONTROL_DISABLE; dcb.fDtrControl = DTR_CONTROL_DISABLE;
    SetCommState (impl->com, &dcb);
    COMMTIMEOUTS t {};
    t.WriteTotalTimeoutConstant = 100;
    t.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts (impl->com, &t);
    return true;
#else
    impl->fd = ::open (key.toRawUTF8(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (impl->fd < 0)
    {
        auto e = errno;
       #if JUCE_LINUX
        if (e == EACCES)
            lastError = String::fromUTF8 ("Sin permiso para la interfaz USB. En una terminal: sudo usermod -aG dialout $USER  y después cerrá sesión y volvé a entrar");
        else
       #endif
        lastError = e == EBUSY ? String::fromUTF8 ("La interfaz está en uso por otro programa (¿QLC+?)") : "No se pudo abrir " + key;
        return false;
    }
    fcntl (impl->fd, F_SETFL, 0);   // de nuevo bloqueante para escribir
    termios t {};
    tcgetattr (impl->fd, &t);
    cfmakeraw (&t);
    t.c_cflag &= ~(tcflag_t) (PARENB | CSIZE | CRTSCTS);
    t.c_cflag |= CS8 | CLOCAL | CREAD;
    if (pro) t.c_cflag &= ~(tcflag_t) CSTOPB; else t.c_cflag |= CSTOPB;   // DMX: 8N2
    cfsetispeed (&t, B115200);
    cfsetospeed (&t, B115200);
    tcsetattr (impl->fd, TCSANOW, &t);
    // Open DMX necesita 250 000 baudios exactos, que no es una velocidad estándar
    if (! pro && ! setSerialSpeed (impl->fd, 250000, true))
    {
        lastError = String::fromUTF8 ("La interfaz no acepta 250 000 baudios");
        ::close (impl->fd); impl->fd = -1;
        return false;
    }
    tcflush (impl->fd, TCIOFLUSH);
    return true;
#endif
}

void UsbDmx::close()
{
#if JUCE_WINDOWS
    if (impl->ft) d2xx::api().close (impl->ft);
    impl->ft = nullptr;
    if (impl->com != INVALID_HANDLE_VALUE) CloseHandle (impl->com);
    impl->com = INVALID_HANDLE_VALUE;
#else
    if (impl->fd >= 0) ::close (impl->fd);
    impl->fd = -1;
#endif
    healthy = false;
}

bool UsbDmx::sendFrame (const Universe& u)
{
    auto packet = pro ? enttecProPacket (u) : openDmxFrame (u);
#if JUCE_WINDOWS
    if (impl->ft)
    {
        auto& a = d2xx::api();
        DWORD written = 0;
        if (! pro)
        {
            if (a.breakOn (impl->ft) != 0) return false;
            spinMicros (120);                 // break (mínimo 88 µs)
            if (a.breakOff (impl->ft) != 0) return false;
            spinMicros (16);                  // marca después del break
        }
        return a.write (impl->ft, packet.getData(), (DWORD) packet.getSize(), &written) == 0 && written == packet.getSize();
    }
    if (impl->com != INVALID_HANDLE_VALUE)
    {
        if (! pro)
        {
            if (! SetCommBreak (impl->com)) return false;
            spinMicros (120);
            ClearCommBreak (impl->com);
            spinMicros (16);
        }
        DWORD written = 0;
        return WriteFile (impl->com, packet.getData(), (DWORD) packet.getSize(), &written, nullptr) && written == packet.getSize();
    }
    return false;
#else
    if (impl->fd < 0) return false;
    if (! pro)
    {
        if (ioctl (impl->fd, TIOCSBRK) != 0) return false;
        spinMicros (120);
        ioctl (impl->fd, TIOCCBRK);
        spinMicros (16);
    }
    return ::write (impl->fd, packet.getData(), packet.getSize()) == (ssize_t) packet.getSize();
#endif
}

// Espera a que el controlador termine de entregar la trama al chip. El FT232R tiene además
// un búfer interno de 256 bytes (~11 ms a 250 kbaud), así que después hay que esperar ese margen.
void UsbDmx::waitDrained (double deadlineMs)
{
    for (;;)
    {
        bool empty = true;
#if JUCE_WINDOWS
        if (impl->ft)
        {
            DWORD rx = 0, tx = 0, ev = 0;
            if (d2xx::api().status (impl->ft, &rx, &tx, &ev) == 0) empty = tx == 0;
        }
        else if (impl->com != INVALID_HANDLE_VALUE)
        {
            COMSTAT st {};
            DWORD errs = 0;
            if (ClearCommError (impl->com, &errs, &st)) empty = st.cbOutQue == 0;
        }
#else
        if (impl->fd >= 0) tcdrain (impl->fd);
#endif
        if (empty || juce::Time::getMillisecondCounterHiRes() > deadlineMs) return;
        juce::Thread::sleep (1);
    }
}

String UsbDmx::stats() const
{
    return String (fps.load(), 0) + " tramas/s" + (errors.load() ? String::fromUTF8 (" · ") + String (errors.load()) + " errores" : String());
}

void UsbDmx::run()
{
#if JUCE_WINDOWS
    timeBeginPeriod (1);
    SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#else
    setPriority (juce::Thread::Priority::highest);
#endif
    double nextTry = 0, windowStart = juce::Time::getMillisecondCounterHiRes();
    int frames = 0, failedInRow = 0;
    while (! threadShouldExit())
    {
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (! healthy)
        {
            if (t0 < nextTry) { juce::Thread::sleep (20); continue; }
            nextTry = t0 + 1000;
            if (! open()) continue;
            healthy = true;
            failedInRow = 0;
            lastError = {};
        }
        Universe u;
        {
            const juce::ScopedLock sl (lock);
            u = data;
        }
        if (! sendFrame (u))
        {
            ++errors;
            // Un error aislado no corta la salida: se reintenta en la próxima trama.
            if (++failedInRow >= 20)
            {
                lastError = String::fromUTF8 ("Interfaz USB desconectada o en uso por otro programa");
                close();
            }
            juce::Thread::sleep (5);
            continue;
        }
        failedInRow = 0;
        // Antes del próximo break: la trama tiene que haber salido completa por el cable.
        // 513 bytes a 250 kbaud = 22,6 ms; luego el búfer interno del chip (~11 ms).
        waitDrained (t0 + 80);
        auto drained = juce::Time::getMillisecondCounterHiRes();
        while (! threadShouldExit())
        {
            auto now = juce::Time::getMillisecondCounterHiRes();
            if (now - t0 >= (pro ? 25.0 : 36.0) && (pro || now - drained >= 12.0)) break;
            juce::Thread::sleep (1);
        }
        ++frames;
        auto now = juce::Time::getMillisecondCounterHiRes();
        if (now - windowStart >= 1000) { fps = frames * 1000.0 / (now - windowStart); frames = 0; windowStart = now; }
    }
#if JUCE_WINDOWS
    timeEndPeriod (1);
#endif
}
}
