#!/bin/sh
# Arma el .deb y el .tar.gz de Linux a partir del ejecutable compilado.
set -e
V="$1"; EXE="$2"; OUT="$3"
ARCH=$(dpkg --print-architecture 2>/dev/null || echo amd64)
ROOT=$(mktemp -d)
install -Dm755 "$EXE" "$ROOT/opt/g-light/G-Light"
install -Dm644 LEEME.txt "$ROOT/opt/g-light/LEEME.txt"
cp -r licencias "$ROOT/opt/g-light/"
install -Dm644 packaging/linux/g-light.desktop "$ROOT/usr/share/applications/g-light.desktop"
install -Dm644 Assets/G-Light.png "$ROOT/usr/share/icons/hicolor/512x512/apps/g-light.png"
install -Dm644 packaging/linux/99-glight-dmx.rules "$ROOT/lib/udev/rules.d/99-glight-dmx.rules"
mkdir -p "$ROOT/usr/bin" && ln -s /opt/g-light/G-Light "$ROOT/usr/bin/g-light"
mkdir -p "$ROOT/DEBIAN"
cat > "$ROOT/DEBIAN/control" <<C
Package: g-light
Version: $V
Section: sound
Priority: optional
Architecture: $ARCH
Maintainer: grobotcr <gabrik1986@gmail.com>
Depends: libasound2 | libasound2t64, libfreetype6, libfontconfig1, libx11-6, libxext6, libxrandr2, libxinerama1, libxcursor1
Description: G-Light, controlador de luces DMX
 Escenas, capas, efectos, shows desde canciones, Art-Net, sACN y USB (Open DMX / Enttec).
C
cat > "$ROOT/DEBIAN/postinst" <<'P'
#!/bin/sh
udevadm control --reload-rules 2>/dev/null || true
udevadm trigger --subsystem-match=tty 2>/dev/null || true
gtk-update-icon-cache -q /usr/share/icons/hicolor 2>/dev/null || true
exit 0
P
chmod 755 "$ROOT/DEBIAN/postinst"
mkdir -p "$OUT"
dpkg-deb --root-owner-group --build "$ROOT" "$OUT/G-Light-$V-Linux-$ARCH.deb"
# Portátil: carpeta con el programa, el ícono y la regla USB
P=$(mktemp -d)/G-Light
mkdir -p "$P"
cp "$EXE" "$P/G-Light"; cp LEEME.txt "$P/"; cp -r licencias "$P/"
cp Assets/G-Light.png "$P/g-light.png"; cp packaging/linux/99-glight-dmx.rules "$P/"
cat > "$P/instalar-permisos-usb.sh" <<'S'
#!/bin/sh
# Permite usar la interfaz DMX USB sin ser administrador (pide la contraseña una vez).
sudo cp "$(dirname "$0")/99-glight-dmx.rules" /etc/udev/rules.d/ && sudo udevadm control --reload-rules && sudo udevadm trigger
echo "Listo. Desconectá y volvé a conectar la interfaz."
S
chmod +x "$P/instalar-permisos-usb.sh" "$P/G-Light"
tar -C "$(dirname "$P")" -czf "$OUT/G-Light-$V-Linux-portable.tar.gz" G-Light
rm -rf "$ROOT"
