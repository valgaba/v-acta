#ifndef STORAGEESTIMATOR_H
#define STORAGEESTIMATOR_H

#include "capture/videodeviceinfo.h"
#include "core/SettingsManager.h"

#include <QSize>
#include <QString>

enum class StorageState
{
    Unknown,
    Normal,
    Warning,
    Critical,
    Error
};

struct StorageInfo
{
    bool valid = false;
    bool approximate = true;
    bool measured = false;
    QString path;
    QString volume;
    quint64 totalBytes = 0;
    quint64 freeBytes = 0;
    quint64 usedBytes = 0;
    double bytesPerSecond = 0.0;
    qint64 secondsRemaining = 0;
    StorageState state = StorageState::Unknown;
    QString message;
};

/* Estima el espacio y el tiempo de grabacion disponible en el volumen real de
   la carpeta de destino. Con CRF no existe un bitrate exacto: se usa un modelo
   conservador basado en resolucion, FPS, codec y calidad. Durante la grabacion
   se sustituye por la tasa real observada en los temporales. */

class StorageEstimator
{
public:
    static StorageInfo estimate(const QString &directory,
                                const RecordingConfig &recording,
                                const VideoFormatInfo &input,
                                const QSize &canvasSize,
                                qint64 measuredBytes = 0,
                                qint64 measuredElapsedMs = 0);

    static double estimatedBytesPerSecond(const RecordingConfig &recording,
                                          const VideoFormatInfo &input,
                                          const QSize &canvasSize);
};

#endif // STORAGEESTIMATOR_H
