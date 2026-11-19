# V-ACTA — Plan obligatorio de pruebas de larga duración

Este plan está pensado para una vídeo-acta de sesión plenaria. No sustituye a
una prueba real: define cómo hacerla, qué medir y cuándo se considera superada.

## Condiciones de la prueba

- Equipo de uso real, no el equipo de desarrollo, cuando sea posible.
- Cámara y micrófono que se usarán en la sesión.
- Resolución y FPS de producción: 1920x1080 a 30 fps, salvo que la instalación
  use otro formato.
- Audio de producción: 48 kHz, 2 canales, si el dispositivo lo admite.
- Composición activa: cámara, reloj, logotipo y al menos un texto.
- Carpeta de grabación en el disco que se usará realmente.
- Espacio libre inicial: al menos 20 GB para la prueba de 3 horas y 35 GB para
  la de 6 horas. El consumo real depende del contenido y de la calidad.
- Windows sin suspensión automática, sin apagado de pantalla y con el equipo
  enchufado.
- No ejecutar otras cargas pesadas durante la prueba.

## Escenarios específicos de entrada/salida

Además de las fases por duración, hay que probar:

**A. Configuración coincidente**

- Cámara 1920×1080 a 25 FPS.
- Salida "Igual que la entrada".
- Debe mostrar "Configuración coincidente" y no haber escalado.

**B. Resolución distinta**

- Cámara 1280×720.
- Salida 1920×1080.
- Debe avisar de ampliación y comprobar CPU, RAM y duración. No debe
  interpretarse como mejora de detalle.

**C. FPS distintos**

- Cámara 30 FPS.
- Salida 25 FPS.
- Comprobar que la duración de vídeo coincide con el reloj y que el audio no se
  acelera ni se retrasa. Buscar duplicaciones o pérdida progresiva.

**D. Equipo limitado**

- Probar 1080p25 y, si no se mantiene, 1280×720 a 25 FPS.
- La aplicación no debe cambiar sola una configuración no validada; el usuario
  elige la alternativa y se documenta el resultado.

**E. Larga duración**

- 30 minutos, 1 hora y 3 horas con composición, reloj, logotipo y audio.
- Aplicar los criterios de aceptación de este documento.

## Secuencia

| Fase | Duración | Objetivo |
|---|---:|---|
| 1 | 1 min | Arranque, pausa, parada y archivo válido |
| 2 | 10 min | Estabilidad de colas y sincronía inicial |
| 3 | 30 min | Deriva de reloj y memoria |
| 4 | 60 min | Sesión corta real |
| 5 | 180 min | Mínimo para una sesión plenaria |
| 6 | 360 min | Resistencia, solo si el equipo lo permite |

No se debe pasar a la fase siguiente si la anterior tiene un fallo de
integridad, sincronización o corrupción.

## Protocolo de cada fase

1. Anotar hora, equipo, cámara, micrófono, resolución, FPS, formato y calidad.
2. Anotar espacio libre y RAM antes de empezar.
3. Iniciar la grabación.
4. A los 10 segundos, comprobar que el contador avanza y el vúmetro se mueve.
5. A la mitad, anotar RAM, CPU y cola de FFmpeg desde el log.
6. Al terminar, detener con el botón, esperar el cierre y no cerrar la
   aplicación hasta que aparezca "Grabación guardada".
7. Anotar duración real medida con un cronómetro externo.
8. Ejecutar la verificación con FFprobe.
9. Reproducir el archivo completo, no solo el principio.
10. Comprobar el final: últimos 30 segundos, audio y vídeo presentes.

## Comandos de verificación

Con FFprobe:

```bat
ffprobe -v error -show_entries format=duration,size,bit_rate ^
  -show_entries stream=index,codec_type,codec_name,duration,nb_frames,^
width,height,avg_frame_rate,sample_rate,channels -of json ^
"V-ACTA_2026-11-19_10-00-00.mp4"
```

Con el script incluido:

```powershell
.\tools\diagnostics\verify-recording.ps1 `
  -Path "C:\ruta\V-ACTA_2026-11-19_10-00-00.mp4" `
  -FfprobePath "C:\ruta\ffprobe.exe"
```

Decodificación completa, para detectar errores que FFprobe no ve:

```bat
ffmpeg -v error -i "archivo.mp4" -map 0:v:0 -f null -
ffmpeg -v error -i "archivo.mp4" -map 0:a:0 -f null -
```

La decodificación completa de 3 horas puede tardar; es obligatoria antes de
considerar la prueba superada.

## Métricas que hay que registrar

| Métrica | Dónde |
|---|---|
| Duración real | cronómetro |
| Duración de vídeo | FFprobe |
| Duración de audio | FFprobe |
| Diferencia vídeo/audio | FFprobe |
| Offset inicial | log `offset=` |
| Tempo aplicado | log `tempo=` |
| Fotogramas | log `frames=` |
| Duplicados | log `dup=` |
| Perdidos | log `drop=` |
| Cola máxima | log `queue=` |
| Backpressure | log `backpressure=` |
| RAM inicial/final | log `ram=` |
| CPU | log `cpu=` |
| Tamaño | FFprobe/Explorer |
| Errores de decodificación | FFmpeg completo |
| Reproducción completa | reproductor |

## Criterios de aceptación

Una fase se considera superada solo si:

- el archivo se abre y se reproduce completo;
- tiene pista de vídeo y pista de audio;
- la duración de vídeo y audio no difiere de la real en más de 250 ms para
  sesiones de hasta 1 hora, ni en más de 500 ms para 3 horas;
- no hay errores de decodificación;
- no hay huecos de audio ni congelaciones visibles;
- la RAM no crece de forma continua y sostenida;
- la cola de FFmpeg no permanece saturada;
- el archivo sobrevive al cierre normal y sigue existiendo después de cerrar la
  aplicación;
- el log no contiene `ERROR` ni `AVISO` sin explicar.

Los umbrales son de aceptación técnica, no una garantía de calidad de sonido;
la sincronía debe comprobarse también escuchando principio, mitad y final.

## Pruebas de fallo controlado

Se harán después de las pruebas limpias:

1. **Cámara desconectada** durante 10 s: debe avisar y seguir grabando con el
   último fotograma y el audio.
2. **Micrófono desconectado**: debe avisar, detener el audio y conservar el
   vídeo.
3. **Disco lleno**: usar una carpeta en un volumen de prueba, nunca el disco de
   trabajo. Debe detenerse antes de corromper y conservar temporales.
4. **Cierre forzado** durante 10 min: comprobar qué queda. Hoy no hay
   recuperación automática; no se debe declarar que el MP4 es válido.
5. **Cierre normal con la X**: debe finalizar y verificar el archivo.

## Resultados de lógica de configuración

El 19/11/2026 se ejecutó un binario de prueba sin cámara para validar únicamente
la lógica de `VideoConfigurationService`:

| Caso | Resultado |
|---|---|
| A: 1080p25 entrada/salida | OK, sin conversión |
| B: 720p → 1080p | OK, detecta ampliación |
| C: 30 → 25 FPS | OK, detecta conversión |
| D: recomendación | OK, elige 1080p25 |
| E: lienzo heredado 1920 desde 720p | OK, detecta ampliación |

También se validó `StorageEstimator` con el volumen real del equipo:

| Caso | Resultado |
|---|---|
| Tasa H.264 1080p25 alta | 972.320 bytes/s, dentro del rango conservador |
| Consulta del volumen de destino | OK, total/libre/tiempo reales |
| Tasa medida 10 MB en 10 s | OK, usa la tasa observada |

Estas pruebas **no** son una grabación real ni sustituyen a las fases de 1 a 6
horas.

## Resultado

Rellenar una tabla por fase:

| Fase | Fecha | Equipo | Duración real | Vídeo | Audio | Dif. | Drop | Dup | Cola máx. | RAM ini/fin | Resultado |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 1 min | | | | | | | | | | | |
| 10 min | | | | | | | | | | | |
| 30 min | | | | | | | | | | | |
| 60 min | | | | | | | | | | | |
| 3 h | | | | | | | | | | | |
| 6 h | | | | | | | | | | | |

No escribir "OK" en la columna de resultado sin haber reproducido y verificado
el archivo completo.
