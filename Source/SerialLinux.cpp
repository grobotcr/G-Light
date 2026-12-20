// Velocidad de puerto serie arbitraria en Linux (termios2). Va en su propio archivo
// porque <asm/termbits.h> choca con <termios.h>.
#if defined (__linux__)
#include <asm/termbits.h>
#include <linux/serial.h>
#include <sys/ioctl.h>

namespace gl
{
bool setSerialSpeed (int fd, int baud, bool lowLatency)
{
    struct termios2 t {};
    if (ioctl (fd, TCGETS2, &t) != 0) return false;
    t.c_cflag &= ~CBAUD;
    t.c_cflag |= BOTHER;
    t.c_ispeed = (speed_t) baud;
    t.c_ospeed = (speed_t) baud;
    if (ioctl (fd, TCSETS2, &t) != 0) return false;
    if (lowLatency)
    {
        // Sin esto, el chip FTDI junta datos 16 ms antes de enviarlos
        struct serial_struct s {};
        if (ioctl (fd, TIOCGSERIAL, &s) == 0) { s.flags |= ASYNC_LOW_LATENCY; ioctl (fd, TIOCSSERIAL, &s); }
    }
    return true;
}
}
#endif
