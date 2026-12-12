# V-ACTA — Auditoría de estabilidad de grabación

Fecha: 2026-11-19

Este documento separa tres cosas:

1. lo que se ha revisado y corregido en código;
2. lo que sigue siendo un riesgo;
3. lo que debe demostrarse con pruebas reales.

**No se ha ejecutado una grabación real de 3 o 6 horas para cerrar esta
auditoría.** El binario compila, pero las pruebas largas deben ejecutarse en el
equipo de uso con cámara, micrófono, composición y disco reales.

## Recorrido auditado

```
VideoDeviceManager (DirectShow / Qt)
        │ QImage
        ▼
CompositionView::renderFrame()  (hilo GUI)
        │ BGRA
        ▼
FfmpegEncoder (QProcess)
        │ rawvideo por stdin
        ▼
FFmpeg libx264 → vídeo temporal MP4

AudioRecorder (hilo de audio de alta prioridad)
        │ PCM WAV
        ▼
audio temporal WAV

RecordingController::stop()
        │
        ▼
FFmpeg mux (copia de vídeo + AAC + atempo/apad)
        │
        ▼
MP4 final
```

## Puntos fuertes encontrados

- El audio se captura en un `QThread` separado con prioridad alta.
- El vídeo se compone en el hilo GUI y se entrega a FFmpeg como `rawvideo`.
- El ritmo de vídeo se basa en un reloj monotónico y no en el número de
  fotogramas que lleguen de la cámara.
- El audio se mide por muestras, no por tiempo de reloj.
- Existe una corrección de deriva de audio mediante `atempo` cuando la
  diferencia supera 80 ms.
- El WAV se drena antes de cerrar y se actualiza su cabecera.
- El vídeo y el audio se escriben primero en temporales y solo al final se
  mezclan en el archivo definitivo.
- El log de grabación registra cola de FFmpeg, backpressure, CPU, RAM,
  fotogramas duplicados/perdidos y duración de audio.

## Riesgos críticos encontrados y corregidos

### 1. Cola de FFmpeg sin límite

Antes solo se esperaba 20 ms cuando la cola superaba 32 MB, pero se seguía
escribiendo. Un FFmpeg más lento que la captura podía acumular cientos de MB o
GB en memoria durante una sesión larga.

Corregido:

- cola máxima de 128 MB;
- escritura parcial comprobada y repetida hasta completar el búfer;
- como máximo se intentan recuperar 3 fotogramas por tic;
- si la cola sigue saturada, se cierra la grabación de forma controlada;
- se avisa al usuario y se conservan los temporales.

### 2. Cierre de FFmpeg demasiado corto

El cierre esperaba 20 s y el mux 60 s. En archivos de varias horas, una
finalización lenta podía matar FFmpeg y perder el archivo.

Corregido:

- espera de cierre del codificador: 120 s;
- espera del mux: 300 s.

### 3. `+faststart` duplicaba la escritura al final

`+faststart` obliga a reescribir el MP4 completo al terminar. En una grabación
de horas esto duplica la E/S, exige espacio adicional y alarga el cierre.

Corregido:

- se eliminó `+faststart` del codificador y del mux;
- el MP4 queda con el índice al final, válido para reproducción local;
- se añadió `-flush_packets 1` para reducir datos retenidos en el proceso.

Esto no convierte el MP4 en tolerante a caídas. Es una decisión de cierre
seguro, no de recuperación ante un cierre forzado.

### 4. Errores de audio solo se registraban en el log

Si el dispositivo de audio fallaba, el vídeo seguía grabándose y el usuario
podía no enterarse.

Corregido:

- se emite `warningOccurred`;
- la ventana muestra el aviso en la barra de estado;
- el audio se detiene y el vídeo continúa sin audio, nunca se simula audio.

### 5. Cámara bloqueada o desconectada

Se añadió un watchdog en `VideoDeviceManager`: si la cámara lleva más de 5 s sin
entregar fotogramas, se emite un error y se intenta reconectar. Si la
reconexión falla durante una grabación, la ventana avisa de que se sigue
grabando con el último fotograma y el audio disponible.

### 6. Falta de espacio en disco

Corregido:

- comprobación inicial: menos de 1 GB libre impide iniciar;
- comprobación cada segundo durante la grabación;
- con menos de 256 MB libres se detiene la grabación para intentar cerrar;
- antes del mux se comprueba que hay espacio para vídeo + audio + margen;
- si no hay espacio para el mux, no se borran los temporales.

### 7. Temporales borrados en caso de error

Antes, un fallo de mux o de cierre llamaba a `cleanup()` y borraba el vídeo y el
audio temporales, que eran la única copia recuperable.

Corregido:

- `cleanup(false)` conserva los temporales;
- el error indica las rutas de vídeo y audio temporales;
- solo se borran tras un cierre y una verificación correctos;
- el destructor también conserva los temporales si la aplicación se cierra
  durante una grabación.

### 8. Cabecera WAV y errores de escritura

Corregido:

- se comprueba la escritura de la cabecera;
- se hace `flush` antes de reescribir los tamaños;
- se comprueba el error de `QFile`;
- se rechaza un WAV que supere el límite de 32 bits.

### 9. `stderr` de FFmpeg sin drenar

El canal de error no se leía hasta el final. Si FFmpeg escribía suficiente
texto, el pipe podía llenarse y bloquear el proceso.

Corregido:

- `stderr` se drena continuamente;
- se conservan los últimos 16 KB para el diagnóstico.

### 10. Verificación mínima del archivo final

Antes de emitir `stopped`, se comprueba que el archivo final existe y no está
vacío. Esto no sustituye a FFprobe ni a una reproducción completa.

### 11. Mezcla final de audio y vídeo

Un fallo al unir el audio con el vídeo dejaba al usuario sin archivo utilizable
después de una sesión de 30 minutos o más. La mezcla se ha convertido en un
proceso con alternativas:

1. **Mezcla con ajuste de audio**: desplazamiento (`-itsoffset`/`-ss`) y
   corrección de reloj (`atempo`), vídeo copiado sin recodificar.
2. **Reempaquetado simple**: sin desplazamiento ni filtros, el camino con menos
   dependencias de FFmpeg. Se reintenta tras una pausa breve porque el antivirus
   o el indexador de Windows pueden mantener bloqueado el archivo recién creado.
3. **Entrega sin audio**: si ninguna mezcla funciona, el vídeo temporal se mueve
   al archivo final (sin recodificar) y el WAV se conserva junto a él. La ventana
   avisa de la situación y de dónde queda el audio.

Además:

- la mezcla se escribe en `<archivo>.part` y solo se renombra si FFmpeg termina
  correctamente, de modo que nunca queda un archivo final truncado;
- se registra en el `.log` la orden completa de cada intento, el código de
  salida, el tiempo empleado, el tamaño obtenido y el `stderr` de FFmpeg;
- el tiempo máximo de espera se calcula a partir de la duración del vídeo, no es
  un valor fijo;
- FFmpeg se ejecuta con `-nostdin` y sin entrada estándar, para que no pueda
  quedarse esperando órdenes del teclado;
- la espera del cierre y de la mezcla procesa eventos: la ventana sigue
  respondiendo y muestra un aviso modal de "finalizando", en lugar de aparecer
  bloqueada durante minutos;
- si todo falla se conservan los temporales y se escribe
  `<nombre>.recuperar.cmd`, un script que repite la mezcla con esas dos rutas.

## Riesgos que siguen abiertos

### A. Cierre forzado o caída de la aplicación

Un MP4 normal con el índice al final puede quedar ilegible si el proceso muere
antes de escribir el `moov`. Los temporales se conservan solo si el cierre pasa
por el destructor; una terminación forzada de Windows no lo garantiza.

Opciones, pendientes de decisión:

1. **MP4 fragmentado**
   - Ventaja: reproducible tras una caída; no necesita reescribir el archivo.
   - Inconveniente: cambia el contenedor; algunos editores/flujos pueden
     comportarse distinto; el archivo puede requerir remux para entrega final.

2. **MKV**
   - Ventaja: muy tolerante a cierres incompletos.
   - Inconveniente: cambia el formato de entrega y la compatibilidad esperada.

3. **Grabación segmentada**
   - Ventaja: se pierde como máximo el segmento actual.
   - Inconveniente: multiplica archivos, complica la vídeo-acta y el mux final.

4. **Recuperación al arrancar**
   - Ventaja: conserva los temporales y permite rehacer el mux.
   - Inconveniente: necesita un registro fiable de sesiones y una interfaz de
     recuperación; no recupera un MP4 sin `moov`.

No se ha cambiado el contenedor ni se ha añadido segmentación en esta etapa.

### B. Deriva de audio

La corrección por `atempo` mantiene la sincronía, pero modifica la velocidad del
audio. En una sesión de 3 horas una deriva de reloj pequeña puede ser inaudible;
una interrupción grande del dispositivo no se puede reconstruir. Hay que medirla
en las pruebas largas y revisar el resultado.

### C. Cambios de dispositivo durante la grabación

La captura y el audio están protegidos contra errores, pero no se garantiza que
el dispositivo se recupere exactamente en el mismo estado. Se avisa al usuario;
no se debe prometer continuidad perfecta.

### D. Carga de CPU y calidad

La composición y la conversión a BGRA se hacen en el hilo GUI. En un equipo
lento, `libx264` puede no seguir el ritmo. Ahora se detecta y se cierra antes de
agotar memoria, pero no se puede garantizar 1080p30 en cualquier CPU.

## Pruebas que faltan

Las pruebas de 1, 10, 30, 60, 180 y 360 minutos están descritas en
`docs/long-recording-test-plan.md`. Ninguna se ha ejecutado para esta auditoría.

## Criterio para considerar una prueba superada

Una prueba no se considerará superada solo porque el archivo exista. Debe:

- abrirse y reproducirse completo;
- tener vídeo y audio;
- tener duración de vídeo y audio coherente con la sesión;
- no presentar huecos, congelaciones o desincronización audible;
- no tener errores en FFprobe/FFmpeg;
- mantener RAM y CPU sin crecimiento continuo;
- conservar el archivo tras el cierre normal.

## Comparación con OBS Studio

| Aspecto | OBS Studio | V-ACTA tras esta auditoría |
|---|---|---|
| Contenedor en caliente | MKV por defecto; MP4 fragmentado o híbrido como alternativa | MKV con clusters de 1 s; el formato final se obtiene al cerrar |
| Mezcla | En streaming: el muxer recibe vídeo y audio desde el primer fotograma | Diferida: vídeo en MKV y audio en WAV; se unen al cerrar copiando el vídeo |
| Sincronía | Reloj monotónico y offsets fijados con el primer paquete de cada flujo | Reloj monotónico de Qt; offset por primer bloque de audio y corrección de deriva con `atempo` |
| Búferes | Interleaver acotado y backpressure real hacia el encoder | Cola de FFmpeg acotada a 128 MB con parada segura; audio en hilo aparte |
| Errores | Códigos explícitos (`ENCODE_ERROR`, `NO_SPACE`...) y `last_error` | Comprobaciones propias y aviso modal; el archivo queda marcado como incompleto |
| Cierre inesperado | MKV reproducible; remux manual desde el menú | MKV + WAV recuperables; la aplicación ofrece recuperarlos al arrancar |
| Vigilancia | No hay watchdog dedicado | Comprobación cada segundo de fotogramas, muestras de audio y proceso FFmpeg |
| Audio ausente | El interleaver espera audio y vídeo; puede quedarse sin emitir | La grabación no se confirma hasta recibir la primera muestra; si el audio falla, se detiene |

La diferencia principal es que OBS muxea en streaming y V-ACTA mezcla al final.
Cambiar a streaming exigiría alimentar audio y vídeo al mismo proceso por dos
tuberías (una de ellas, nombrada en Windows). Se ha descartado por ahora para no
introducir una dependencia frágil: el coste actual es una copia adicional del
vídeo al cerrar y una ventana de pérdida que la recuperación cubre.

## Cambios de esta auditoría

1. **Contenedor de trabajo Matroska** con `-cluster_time_limit 1000` y
   `-cluster_size_limit 1000000`. Sin esos límites, FFmpeg acumulaba el cluster
   y una caída dejaba el archivo con solo la cabecera (comprobado).
2. **Mezcla con formato explícito**: el archivo se escribe como `<destino>.part`
   y FFmpeg no podía deducir el contenedor; ahora se pasa `-f mp4|mov|matroska|avi`.
   Sin este arreglo toda grabación se entregaba sin audio.
3. **WAV con cabecera actualizada cada segundo**, para que el audio siga siendo
   legible si el proceso muere.
4. **Puerta de inicio de audio**: `start()` no emite `started()` hasta recibir la
   primera muestra; si no llega en 4 s, aborta con error.
5. **Vigilancia en ejecución** cada segundo: el proceso FFmpeg debe seguir vivo,
   los fotogramas deben avanzar y el audio debe crecer. Si algo se detiene, se
   cierra la grabación con un motivo y se marca como incompleta.
6. **Fallo de cámara o de captura**: la grabación se detiene en lugar de seguir
   con el último fotograma o con el cartel «Sin señal».
7. **Fallo del codificador**: el MKV parcial se intenta cerrar igualmente, con el
   audio disponible, en lugar de darlo todo por perdido.
8. **Verificación estricta**: duración, pista de audio y archivo legible; si algo
   no cuadra, el diálogo final avisa de que la grabación está incompleta.
9. **Recuperación al arrancar**: se detectan parejas `.*_video.mkv` +
   `.*_audio.wav` sin archivo final y se ofrecen para unirlas sin recodificar.
10. **Detección de audio silencioso**: se registra el pico de toda la sesión; a
    partir de 10 s se avisa si el pico no supera −50 dBFS y, al cerrar, la
    grabación se marca incompleta si está por debajo de −60 dBFS. El pico se
    anota en cada línea del registro (`audio_peak`).

## Pruebas automáticas ejecutadas

Se compilaron dos ejecutables de prueba independientes del proyecto principal:

- `tools/recording-selftest`: 20 comprobaciones. Codificación completa y cierre;
  corte brusco del codificador y remux del MKV resultante; audio real del sistema
  (4 s), cabecera WAV, copia del WAV a mitad de grabación y recuperación de una
  sesión interrumpida con audio. Resultado: **20/20**.
- `tools/recording-e2e`: 23 comprobaciones con el `RecordingController` real y la
  composición de V-ACTA (Qt *offscreen*): grabación de 12 s con micrófono real,
  pausa de 2 s (8 s efectivos), caída provocada de FFmpeg durante la grabación y
  entrada de audio inexistente. Resultado: **23/23**.

Quedan sin ejecutar las pruebas con cámara real y las de 3 y 6 horas.
