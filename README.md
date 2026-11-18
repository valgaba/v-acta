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

La aplicación ya captura, compone y graba: la señal de cámara se mezcla con textos, imágenes y reloj, y el resultado se codifica con FFmpeg en MP4, MOV, MKV o AVI, con audio opcional de la entrada elegida en Opciones. La pausa detiene vídeo y audio para que el tiempo en pausa no aparezca en el archivo. El **vúmetro permanece activo** mientras haya una entrada de audio seleccionada, incluso sin grabar, para poder ajustar el nivel de antemano. Cada **reloj** admite fecha y hora con formato propio, configurable en el panel **Propiedades** (`HH:mm:ss`, `dd-MM-yy HH:mm:ss`, fecha larga, etc.).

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
│   │   └── recordingcontroller.* Grabación, pausa y mezcla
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

## Dependencias y licencia

- Código de V-ACTA: **GPLv3**.
- Interfaz y recursos gráficos derivados de **RADIT** (Victor Algaba, GPLv3).
- **FFmpeg**: build GPLv3 (gyan.dev, *essentials*), distribuido en `tools/` con su aviso de licencia.

El icono `src/icons/v-acta.ico` es una propuesta provisional y se revisará en la fase visual.
