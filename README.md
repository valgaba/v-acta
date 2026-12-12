# V-ACTA

Aplicación nativa de Windows para **captura, composición y grabación audiovisual**, construida en C++ con Qt 6.7.0 y qmake. Su interfaz reproduce la identidad visual de **RADIT** (proyecto de referencia), adaptada a un estudio de vídeo: previsualización en directo, capas de texto, imágenes y reloj, y grabación del resultado compuesto.

## Estado

| Fase | Contenido | Estado |
|---|---|---|
| 1 | Análisis de RADIT y propuesta de arquitectura | Completada |
| 2 | Estructura, `v-acta.pro`, recursos y esqueleto compilable | Completada |
| 3 | Interfaz: paneles reales, dispositivos, opciones y persistencia | Completada |
| 4 | Captura de vídeo y previsualización | Completada |
| 5 | Composición por capas (texto, imagen, reloj) | Completada |
| 6 | Grabación con FFmpeg | **En revisión** |
| 7 | Proyectos `.vacta` | Pendiente |
| 8 | Pruebas y rendimiento | Pendiente |

La aplicación ya captura, compone y graba: la señal de cámara se mezcla con textos, imágenes y reloj, y el resultado se codifica con FFmpeg en MP4, MOV, MKV o AVI, con audio opcional de la entrada elegida en el panel **Dispositivos**. La pausa detiene vídeo y audio para que el tiempo en pausa no aparezca en el archivo. El **vúmetro permanece activo** mientras haya una entrada de audio seleccionada, incluso sin grabar, para poder ajustar el nivel de antemano. Cada **reloj** admite fecha y hora con formato propio, configurable en el panel **Propiedades** (`HH:mm:ss`, `dd-MM-yy HH:mm:ss`, fecha larga, etc.).

## Requisitos

- **Qt 6.7.0** (MinGW 11.2.0 64-bit) en `C:\Qt\6.7.0\mingw_64`.
- Módulos Qt: *Core, Gui, Widgets, Multimedia, Svg*.
- **FFmpeg estático** en `tools/ffmpeg.exe` (build GPL de gyan.dev, sin DLL). Se copia a `out/bin/tools/` al compilar.
- Compilador: MinGW 11.2.0 de `C:\Qt\Tools\mingw1120_64`.

## Estructura

```text
v-acta/
├── v-acta.pro                Proyecto qmake
├── v-acta.qss                Hoja de estilos (identidad RADIT)
├── v-acta.rc                 Icono y version info de Windows
├── prepare-runtime.ps1       Copia QSS y herramientas a out/bin
├── tools/
│   ├── ffmpeg.exe            Motor de codificación (estático)
│   └── LICENSE.txt           GPLv3 de FFmpeg
├── src/
│   ├── main.cpp
│   ├── mainwindow.h/.cpp
│   ├── capture/
│   │   └── videocapture.*    QCamera + QVideoSink, formatos y errores
│   ├── composition/
│   │   ├── overlayitem.*     Base de los elementos (geometría, rotación)
│   │   ├── textoverlayitem.* Texto con fuente, contorno, sombra y fondo
│   │   ├── imageoverlayitem.* Imagen/SVG con proporción y recorte
│   │   ├── clockoverlayitem.* Reloj con hora/fecha y formato configurable
│   │   └── compositionview.* Lienzo, selección, tiradores y render
│   ├── recording/
│   │   ├── ffmpegencoder.*   Codificación por proceso FFmpeg
│   │   ├── audiorecorder.*   Captura de audio a WAV
│   │   ├── recordingcontroller.* Grabación, pausa y mezcla
│   │   └── recordingdiagnostics.* Registro técnico de la sesión
│   ├── core/
│   │   ├── ThemeLoader.*     Carga de v-acta.qss
│   │   └── SettingsManager.* config.json (audio, vídeo, grabación)
│   ├── widgets/
│   │   ├── frame.*           Panel base RADIT
│   │   ├── button.*          Botón con SetIcon()
│   │   ├── label.*           Etiqueta base
│   │   ├── panel.*           Panel con barra de título y cierre
│   │   ├── dialogframe.*     Diálogo sin marco con barra de título
│   │   ├── devicespanel.*    Cámaras, activar/desactivar y selección
│   │   ├── previewpanel.*    Área central de previsualización
│   │   ├── layerspanel.*     Capas: ver, bloquear, ordenar, duplicar
│   │   ├── propertiespanel.* Propiedades del elemento seleccionado
│   │   ├── levelmeter.*      Barra de nivel animada con marca de pico
│   │   ├── vumeter.*         Vúmetro estéreo L/R de la grabación
│   │   ├── recordingpanel.*  REC, pausa, detener, tiempo, VU y estado
│   │   ├── optionsdialog.*   Opciones de audio y grabación
│   │   └── aboutdialog.*     Acerca de V-ACTA
│   ├── icons/                Iconos RADIT + iconos nuevos + v-acta.ico
│   └── v-acta.qrc
└── out/bin/                  Resultado de compilación y recursos de ejecución
```

## Compilación

Con **Qt Creator**: abrir `v-acta.pro`, seleccionar el kit *Qt 6.7.0 MinGW 64-bit* y compilar.

Con **qmake** en consola:

```bat
cd "C:\Users\victo\Desktop\proyectos qt\v-acta"
C:\Qt\6.7.0\mingw_64\bin\qmake.exe v-acta.pro
C:\Qt\Tools\mingw1120_64\bin\mingw32-make.exe -j8
```

El ejecutable queda en `out\bin\v-acta.exe`. El paso `QMAKE_POST_LINK` copia `v-acta.qss` y `tools\ffmpeg.exe` a `out\bin`.

> La compilación y las pruebas las realiza el usuario; este repositorio no incluye binarios generados.

## Ejecución

```bat
out\bin\v-acta.exe
```

Al ejecutarse se crean junto al ejecutable:

- `config.json`: fuente de audio, cámara elegida y valores de grabación.
- `interface.ini`: geometría, divisores y visibilidad de los paneles.

## Propiedades del dispositivo

La lista de cámaras permite abrir las propiedades de cada dispositivo con:

- clic derecho → **Propiedades…**;
- doble clic sobre el dispositivo;
- botón de engranaje del panel.

Debajo de la lista de cámaras, el panel **Dispositivos** reserva la mitad inferior
a la entrada de audio: un marco con el mismo borde y fondo que la lista de
cámaras que contiene el desplegable (`Sin audio` incluido). Es el único sitio
donde se elige la entrada que se graba. Si la entrada guardada no está conectada
aparece como `(no disponible)` y la selección no se pierde.

La ventana sigue una disposición inspirada en OBS: vista previa de la captura
activa arriba, selector de dispositivo, formulario de resolución/FPS/formato y
botones «Por defecto», «Aplicar», «Aceptar» y «Cancelar». La vista previa
reutiliza los fotogramas de la captura existente; no abre una segunda cámara.

La ventana muestra el `DevicePath` y la sección **Formato** con las
resoluciones, formatos de píxel y rangos de FPS reales. Con DirectShow activo
se usan los formatos nativos enumerados por `IAMStreamConfig`; si se usa Qt, se
muestran los de `QCameraFormat`. No se generan opciones que la cámara no
exponga.

Con DirectShow activo también aparece el botón **Controles de imagen…**, que
abre un formulario flotante con deslizadores verticales para brillo, contraste,
saturación, exposición, enfoque, zoom y el resto de controles que el driver
exponga. Se leen sus rangos, paso, valor actual y modo automático o manual; los
no disponibles no se muestran. La página del fabricante queda pendiente.

El desplegable de FPS ofrece las mismas opciones que OBS: **Emparejar con los
FPS de salida**, **FPS máximos** y los valores concretos que admite la cámara.

Al aplicar un formato se detiene la captura, se arranca de nuevo, se espera a
que la cámara esté activa, se lee el formato efectivo y, si no coincide, se
restaura el anterior. La configuración se guarda en `config.json` dentro de
`videoDevices`, usando la ruta estable del dispositivo como clave.

`VideoDeviceManager` intenta primero `DirectShowCaptureBackend` y, si el grafo
no se puede crear o conectar, cae en `QtCaptureBackend`. Solo uno de los dos
mantiene la cámara abierta. La ventana usa los formatos nativos y los controles
DirectShow cuando están disponibles.

## Panel de grabación y almacenamiento

El panel inferior ocupa todo el ancho disponible y se organiza en una fila para
reducir al mínimo su altura:

- REC, pausa y detener;
- duración y estado;
- vúmetro con el volumen de entrada justo debajo;
- dispositivo, resolución de salida, FPS y calidad;
- `ALMACENAMIENTO` con espacio libre y tiempo estimado;
- `CPU` con el uso total del sistema.

El volumen está justo debajo del vúmetro y con su misma anchura. La entrada de
audio se elige en el desplegable del panel **Dispositivos**; `Sin audio` graba
solo vídeo. La cámara se sigue gestionando desde ese mismo panel.

El orden derecho es:

```text
... | 1920 x 1080 | 25 FPS | Calidad: Alta | ALMACENAMIENTO: 237,7 GB · 72 h 49 min | CPU: 37 %
```

`ALMACENAMIENTO` usa el volumen real de la carpeta de destino. El disco, el
espacio total/usado y la barra de capacidad no se muestran.

La estimación usa la resolución, FPS, códec, calidad y audio configurados, más
un margen de contenedor. Con CRF el resultado es aproximado. Durante una
grabación se sustituye por la tasa real de crecimiento de los temporales. Los
umbrales internos son 10 minutos/512 MB para crítico y 3 horas/5 GB para
advertencia; se reservan 256 MB para el cierre del archivo. El color del texto
cambia según ese estado.

## Configuración de vídeo

V-ACTA separa dos grupos:

- **Cámara (entrada):** dispositivo, resolución, FPS y formato de píxel reales.
  Se eligen en **Propiedades de la cámara**.
- **Grabación (salida):** resolución, FPS, códec y calidad. Se eligen en
  **Opciones**.

La opción **Igual que la entrada** usa el formato efectivo de la cámara para la
salida, sin escalar ni cambiar FPS. Si la salida no coincide, la interfaz avisa
de la conversión; si se amplía, avisa de que no se crea detalle real. La
relación se muestra también en las propiedades de la cámara.

La calidad se aplica como CRF en H.264/H.265 (18 alta, 22 media, 26 baja) o
`q:v` en MPEG-4. No cambia la resolución ni los FPS. DirectShow no expone
espacio de color y rango en los formatos actuales; la interfaz lo indica en
lugar de inventar valores.

## Diagnóstico

Cada grabación genera un `.log` junto al vídeo con fotogramas debidos, enviados,
duplicados y perdidos, tiempo de render, cola de FFmpeg, duración de audio,
desfase inicial, CPU y RAM. La ventana final muestra la ruta del registro.

La captura de audio se ejecuta en un hilo dedicado de alta prioridad, separada
de la composición. El texto cachea su trazado para no reconstruirlo en cada
fotograma; el reloj solo lo renueva cuando cambia el segundo.

Herramientas independientes:

- `tools/video-probe`: sonda DirectShow de solo lectura que exporta formatos y
  controles a JSON. Instrucciones en `tools/video-probe/README.md`.
- `tools/diagnostics/system-report.ps1`: informe del equipo (Windows, CPU, RAM,
  GPU, cámaras y códecs de FFmpeg).
- `tools/diagnostics/analyze-recording.ps1`: compara varios `.log` y resume
  duración de vídeo/audio, deriva, tempo aplicado, FPS, drops, CPU y RAM.
- `tools/diagnostics/verify-recording.ps1`: comprueba duraciones, pistas, tamaño
  y diferencia vídeo/audio de un archivo con FFprobe.
- `tools/recording-selftest`: pruebas del codificador, audio real, corte brusco
  y recuperación sin recodificar.
- `tools/recording-e2e`: grabación completa con el controlador real (Qt
  *offscreen*), pausa, caída del codificador y entrada de audio no válida.

## Estabilidad de grabaciones largas

La auditoría técnica y las correcciones aplicadas están en
[`docs/recording-stability-audit.md`](docs/recording-stability-audit.md). El
protocolo obligatorio de 1 minuto a 6 horas está en
[`docs/long-recording-test-plan.md`](docs/long-recording-test-plan.md).

El vídeo se codifica siempre en **Matroska** con clusters de un segundo, aunque
la entrega sea MP4/MOV: una interrupción deja un archivo legible y el formato
final se obtiene copiando el flujo, sin recodificar. El WAV actualiza su cabecera
cada segundo. Durante toda la sesión se vigila que lleguen fotogramas, que lleguen
muestras de audio y que el codificador siga vivo; si un componente esencial falla,
la grabación se detiene y se avisa, en lugar de continuar con un acta incompleta.
Al arrancar, si quedan temporales de una sesión interrumpida, se ofrece
recuperarlos.

Una grabación solo se considera protegida cuando se ha cerrado, verificado con
FFprobe y reproducido completa. Las pruebas automáticas del motor y de grabación
completa (`tools/recording-selftest` y `tools/recording-e2e`) se han ejecutado en
este equipo; las de 3 y 6 horas con cámara real siguen pendientes.

## Dependencias y licencia

- Código de V-ACTA: **GPLv3**.
- Interfaz y recursos gráficos derivados de **RADIT** (Victor Algaba, GPLv3).
- **FFmpeg**: build GPLv3 (gyan.dev, *essentials*), distribuido en `tools/` con su aviso de licencia.

El icono `src/icons/v-acta.ico` es una propuesta provisional y se revisará en la fase visual.
