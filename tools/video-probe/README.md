# video-probe

Sonda independiente de capacidades DirectShow para V-ACTA.

No forma parte de `v-acta.pro`. Solo consulta el dispositivo: enumera formatos,
`IAMVideoProcAmp`, `IAMCameraControl` y páginas de propiedades. No aplica
cambios y libera el filtro al terminar.

## Compilar

```bat
cd "C:\Users\victo\Desktop\proyectos qt\v-acta\tools\video-probe"
C:\Qt\6.7.0\mingw_64\bin\qmake.exe video-probe.pro
C:\Qt\Tools\mingw1120_64\bin\mingw32-make.exe -j8
```

El ejecutable queda en `bin\video-probe.exe`.

## Ejecutar

Cierra V-ACTA y cualquier aplicación que use la cámara (OBS, Teams, navegador).

```bat
set PATH=C:\Qt\6.7.0\mingw_64\bin;%PATH%
bin\video-probe.exe --output video-probe.json
```

También se puede ejecutar desde Qt Creator. El JSON se guarda en la ruta
indicada o, por defecto, en `video-probe.json` del directorio actual.

## Qué contiene el JSON

- `host`: sistema, kernel y arquitectura.
- `deviceCount` y `devices`.
- Por dispositivo:
  - `name`, `description`, `devicePath`, `filterName`;
  - `available`;
  - `formatCount` y `formats` (ancho, alto, FPS, formato de píxel, GUID);
  - `videoProcAmp`: brillo, contraste, tono, saturación, nitidez, gamma,
    color enable, balance de blancos, contraluz y ganancia;
  - `cameraControl`: pan, tilt, roll, zoom, exposición, iris y enfoque;
  - `propertyPages`: número de páginas del fabricante;
  - `errors`: capacidades que no se pudieron consultar.

Cada control incluye `supported`, rango, paso, valor por defecto, valor actual,
flags, `auto`, `manual` y `readOnly`. Los controles no soportados aparecen con
`supported: false` y el HRESULT, para dejar constancia.

## Limitaciones

- La sonda no abre el grafo de captura ni inicia streaming; algunos drivers
  pueden requerir que el filtro esté conectado para devolver ciertos controles.
- Si el dispositivo está en uso, `BindToObject` puede fallar; ciérralo antes.
- No se consultan propiedades extendidas `IKsControl` en esta versión.
