G-LIGHT Studio 0.5  /  Windows · Chrome o Edge
Abrí G-Light.html para simular. En Windows x64 descomprimí el paquete portátil y ejecutá Iniciar.cmd. El código fuente de GitHub requiere Node.js 22 o posterior si no está incluida la carpeta runtime. El servidor se limita a 127.0.0.1:17861. Mantené la terminal y la pestaña activas. No está validado para producción. La temporización depende del navegador.

1  PATCH
La demo tiene 18 luces genéricas. Nuevo limpia el proyecto. En Patch + elegí perfil, universo Art-Net desde 0, dirección DMX desde 1 y cantidad. Contrastá cada modo con el manual. X es un canal manual sin semántica, no un perfil automático de cabeza móvil. El selector de color pone X en cero. No conectes efectos especiales. Arrastrá los símbolos para reubicar. Para editar canales individuales elegí Ninguna y luego una sola luz.

2  ESCENAS
Seleccioná el grupo y usá Crear escenas. Una ola reparte los colores, respirar alterna intensidad, barrido mueve el acento y fijo toma el primer color. El resto de luces mantiene su estado capturado. La escena se agrega al banco y se ejecuta al tocarla. Guardar descarga un JSON con patch, escenas, tempo y mapa MIDI. Al abrirlo, volvé a elegir las entradas MIDI. Guardá antes de retirar luces.

3  MIDI
Conectá el controlador antes de abrir el navegador. MIDI > elegir uno o varios puertos con Ctrl > elegir una fuente de reloj o tempo manual > Aplicar. Los puertos comparten el mapa. Usá canales distintos para separar equipos. Aprender MIDI > destino > Esperar mensaje. Enviá una nota, CC o Program Change. Para master usá CC. CC de botones se activa desde 64. N1/60 indica canal 1 y nota 60. Ejemplo con Prime y GLoop: elegí PRIME si está disponible, asigná notas 60 a 65 a seis escenas, luego CC 7 al master. Los pulsos de reloj del puerto seleccionado actualizan BPM. Sin realimentación LED ni MIDI Out.

4  SALIDA
Usá una red de pruebas aislada. Un destino IPv4 privado, UDP 6454. Máximo 16 universos. Verificá que no exista otro emisor en el mismo universo. Los canales sin asignar salen en cero. Blackout envía todo a cero, incluidos auxiliares. Antes de cerrar, STOP, verificá el estado físico y desactivá Art-Net. Configurá el comportamiento del nodo ante pérdida de señal. La simulación es esquemática.

5  QLC+
El acceso Abrir-QLC.cmd abre la instalación de QLC+ en C:\QLC+5. Esta edición usa proyectos JSON propios. No incorpora todavía el motor nativo de QLC+, sus plugins USB ni la importación QXW.

Pruebas automatizadas con Node 22 o posterior

    node --test tests/control.test.cjs

6  CONTROL DE QLC+ 5.3
Abrí tu QXW en QLC+ con su servidor web activo en el puerto 9999 de la misma PC. Iniciá G-Light mediante Iniciar.cmd y pulsá QLC+. Revisá los botones en modo de lectura antes de habilitar el control. Podés asignarles MIDI desde G-Light. Evitá duplicar la asignación en QLC+. Los botones Flash quedan excluidos. Desconectá y volvé a conectar al cambiar de proyecto en QLC+.

STOP y blackout locales no detienen QLC+. Detené la reproducción desde QLC+ antes de desconectar. El control remoto y la salida Art-Net propia son excluyentes.

7  PERFIL QXF
Elegí Perfil QXF, abrí la definición del fabricante y seleccioná el modo. Revisá dimmer (D) y colores RGBW. Los canales X quedan manuales y parten de cero. Verificá obturador y funciones especiales según el manual antes de emitir DMX. Probá primero en simulación.

8  ESCENAS INDEPENDIENTES

Capturar escena guarda el estado actual antes del master y blackout en el banco. Activá un botón y elegí Guardar escena para descargarlo con todos sus pasos y el patch. Abrir JSON · QXW agrega esa escena si el orden, universos, canales y perfiles coinciden. Si difieren, ofrece reemplazar el proyecto completo. Guardar descarga el banco y sus asignaciones MIDI. No hay autoguardado.

Los archivos QXW se convierten localmente, sin abrir QLC+. Se leen Fixture y Scene con FixtureVal, Show de una pista activa con escenas consecutivas desde cero y Chaser Forward Loop con tiempos explícitos. Los Shows terminan en cero. Se aproximan los fundidos de entrada y no se reproducen fundidos de salida, audio, scripts, EFX, mezclas por capas ni automatizaciones externas. Los pasos internos se agrupan bajo su secuencia. Las escenas sueltas y las enlazadas a botones quedan en el banco. Los canales omitidos pasan a cero. Los perfiles desconocidos usan X y el master no los atenúa. Confirmá el modo de los equipos y los valores antes de habilitar salida. El mapeo MIDI solo propone notas de canal 1 cuando el número del título coincide con el canal de entrada menos 128. Revisá el mapa antes de conectar el controlador.

9  CAPTURA DESDE OTROS PROGRAMAS

En una red de pruebas, configurá el mismo patch en ambos equipos. En Lightkey u otro emisor enviá Art-Net unicast a la IP de la PC con G-Light, con universos desde 0. Mantené una escena fija. Con las salidas de G-Light desactivadas pulsá Capturar Art-Net. Durante cinco segundos escucha UDP 6454. Verificá la IP de origen y poné nombre a la escena. Se toma una trama por universo del mismo emisor. No se recuperan nombres originales, movimientos, tiempos ni archivos nativos de Lightkey. Apagá la salida del otro programa antes de usar G-Light para emitir.
