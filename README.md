# G-Light

Controlador DMX nativo para Windows (C++ / JUCE). Patch de luminarias, asistente de escenas, Simple Desk,
Show Manager, monitor de universos, salidas por universo (Art-Net, sACN, Enttec DMX USB Pro), entrada Art-Net,
mapa MIDI con reloj, control web desde el celular, importación de QXW/QXF (QLC+), GDTF, MVR y USITT ASCII,
y control remoto de la consola virtual de QLC+.

## Descargar

Cada cambio en `main` genera el instalador (`G-Light-x.y.z-Instalador.exe`) y la versión portátil (`.zip`)
en **Actions → G-Light Windows → Artifacts**. Al publicar una etiqueta `v*` también se suben a **Releases**.

## Compilar

Windows: Visual Studio 2022 con C++, CMake y Git.

```
cmake -S . -B build -A x64 -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release
```

El ejecutable queda en `build/GLight_artefacts/Release/G-Light.exe` (runtime estático, sin dependencias).

## Estructura

- `Source/Formats.cpp` GDTF, MVR y USITT ASCII.
- `Source/Web.*` control web.
- `Source/Pages.*` Simple Desk, Shows, Universos y Entradas/Salidas.
- `Source/Core.*` modelo, mezcla, protocolos, JSON, QXW/QXF y MIDI (sin interfaz, probado).
- `Source/Show.*` estado en vivo compartido entre la interfaz y el motor.
- `Source/Net.*` motor de salida a 40 Hz, puerto serie, captura y cliente QLC+.
- `Source/MainComponent.*`, `Dialogs.*` interfaz.
- `tests/CoreTests.cpp` pruebas.
- `installer/G-Light.iss` instalador (Inno Setup).

La versión HTML anterior está en el historial, commit `b98e34d` (G-Light 0.5).
