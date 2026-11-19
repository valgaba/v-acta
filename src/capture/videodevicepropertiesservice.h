#ifndef VIDEODEVICEPROPERTIESSERVICE_H
#define VIDEODEVICEPROPERTIESSERVICE_H

#include "capture/videodeviceinfo.h"
#include "core/SettingsManager.h"

#include <QList>
#include <QString>

/* Capacidades reales de los dispositivos a traves de Qt Multimedia.

   DirectShow añadira mas adelante formatos exactos y controles. Este servicio
   no inventa opciones: solo devuelve lo que QCameraDevice.videoFormats()
   expone. */

class VideoDevicePropertiesService
{
public:
    static QList<VideoDeviceInfo> devices();
    static VideoDeviceInfo device(const QString &devicePath);
    static QList<VideoFormatInfo> formats(const QString &devicePath);
    static VideoFormatInfo formatFromConfig(const QString &devicePath,
                                            const VideoFormatConfig &config);
    static VideoFormatInfo defaultFormat(const QString &devicePath);
    static VideoFormatConfig configFromFormat(const VideoFormatInfo &format);
    static QCameraFormat cameraFormatFor(const QString &devicePath,
                                        const VideoFormatInfo &format);

    static QString pixelFormatName(QVideoFrameFormat::PixelFormat format);
    static QString resolutionText(const QSize &resolution);
};

#endif // VIDEODEVICEPROPERTIESSERVICE_H
