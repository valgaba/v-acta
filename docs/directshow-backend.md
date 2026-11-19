# Backend de captura DirectShow — implementación inicial

Documento de diseño y estado. La etapa 1 integró la fachada, la ventana de
propiedades, los formatos Qt y la persistencia. La etapa 2 incorpora un backend
DirectShow real para captura: enumeración de dispositivos, `IAMStreamConfig`,
grafo con SampleGrabber, fotogramas RGB y fallback a Qt.

## Estado

- `DirectShowCaptureBackend` abre la cámara, selecciona formato y entrega
  `QImage` a `VideoDeviceManager`.
- `VideoDeviceManager` intenta DirectShow y cae en Qt si el grafo falla.
- Solo un backend mantiene la cámara abierta.
- La captura usa el formato nativo y convierte MJPEG/YUY2/UYVY/NV12/RGB a RGB.
- La ventana enumera los formatos nativos con `IAMStreamConfig` cuando
  DirectShow está activo.
- La sección **Controles de imagen** abre un formulario flotante con
  deslizadores verticales, leyendo `IAMVideoProcAmp` e `IAMCameraControl`, con
  rango, paso, valor y modo automático/manual.
- El desplegable de FPS ofrece emparejar con la salida, FPS máximos y valores
  concretos.
- La página del fabricante y la persistencia de los controles de imagen son la
  siguiente etapa.

## Objetivo

Añadir propiedades reales por dispositivo (formatos, controles y página del
fabricante) y reducir el coste de captura, manteniendo Qt Multimedia como
respaldo. La captura actual no se sustituye hasta validar la sonda.

## Capas

```text
DevicesPanel
  └─ VideoDeviceManager
       ├─ QtCaptureBackend (activo)
       └─ DirectShowCaptureBackend (pendiente)

VideoCapture
  └─ backend Qt interno de QtCaptureBackend

VideoDevicePropertiesDialog
  └─ VideoDevicePropertiesService
       └─ QCameraDevice.videoFormats() (etapa 1)

VideoDeviceSettingsStore
  └─ config.json → videoDevices[devicePath]
```

## Interfaz de captura

```cpp
class IVideoCaptureBackend : public QObject {
public:
    virtual QString name() const = 0;
    virtual bool start(const QString &devicePath,
                       const VideoFormatInfo &format,
                       QString *error) = 0;
    virtual void stop() = 0;
    virtual bool isActive() const = 0;
    virtual QString activeDevicePath() const = 0;
    virtual VideoFormatInfo activeFormat() const = 0;
signals:
    void frameReady(const QImage &image);
    void formatChanged(const QSize &resolution, qreal frameRate);
    void errorOccurred(const QString &message);
};
```

- `QtCaptureBackend` es el backend activo en la etapa 1.
- `DirectShowCaptureBackend` no abre la cámara: devuelve un error explícito
  mientras no se valide la sonda.
- `VideoCapture` conserva la captura Qt y añade `startWithFormat()`.
- El timestamp DirectShow se añadirá cuando exista el backend real; no se
  simula en la interfaz actual.

## Interfaz de propiedades

```cpp
struct VideoControlInfo {
    QString id;
    QString name;
    long propertyId;
    long minimum;
    long maximum;
    long step;
    long defaultValue;
    long currentValue;
    long flags;
    bool automaticSupported;
    bool manualSupported;
    bool readOnly;
};

struct VideoFormatInfo {
    int width;
    int height;
    double fps;
    QString pixelFormat;
    GUID subtype;
};
```

- Los controles se construyen solo si `GetRange` funciona.
- Se lee `Get` para el valor actual.
- `Set` se aplica y se vuelve a leer; si no coincide, se informa y se restaura.
- `ISpecifyPropertyPages` decide si se muestra el botón del fabricante.

## Backend DirectShow

- Hilo COM propio con `CoInitializeEx` y bucle de mensajes.
- Enumeración con `ICreateDevEnum` y `CLSID_VideoInputDeviceCategory`.
- Identidad por `DevicePath`, con `FriendlyName` y `Description`.
- Formatos con `IAMStreamConfig` (`GetStreamCaps`/`SetFormat`/`GetFormat`).
- Controles con `IAMVideoProcAmp` e `IAMCameraControl`.
- Página del fabricante con `ISpecifyPropertyPages` + `OleCreatePropertyFrame`.
- Captura con `ICaptureGraphBuilder2` y un sample grabber; conversión a
  `QImage` para RGB24/YUY2/NV12/MJPEG.
- H.264 queda fuera de la primera versión hasta integrar un decodificador.

## Transacción de aplicación

1. Detener el grafo si el cambio lo requiere.
2. Guardar formato y controles actuales.
3. Aplicar.
4. Leer de nuevo (`GetFormat`/`Get`).
5. Si falla, restaurar y reiniciar.
6. Si se está grabando, rechazar el cambio con un mensaje claro.

## Persistencia

```json
"videoDevices": {
  "<DevicePath>": {
    "name": "...",
    "backend": "directshow",
    "format": {"width": 1280, "height": 720, "fps": 25, "pixelFormat": "YUY2"},
    "controls": {
      "brightness": {"value": 0, "auto": false}
    }
  }
}
```

- Se guarda el valor leído tras aplicar, no el solicitado.
- Si el dispositivo no está, se conserva la entrada y no se aplica a otro.
- El futuro `.vacta` guardará el dispositivo y un posible override de formato;
  las preferencias del dispositivo seguirán siendo globales.

## Riesgos

- DirectShow es legacy; se usa por compatibilidad UVC y por OBS.
- Algunos drivers no exponen controles hasta que el filtro está conectado.
- El acceso a la cámara suele ser exclusivo.
- Los formatos comprimidos (H.264) necesitan decodificador.
- La página del fabricante es modal y puede tardar.

## Pruebas

- Sonda JSON en el equipo real.
- Aplicar cada formato y comprobar `GetFormat`.
- Aplicar cada control y comprobar `Get`.
- Desconectar/reconectar y comprobar que no se aplica a otra cámara.
- Grabar 60 s con el formato aplicado y verificar duración/sincronización.
