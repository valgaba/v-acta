#ifndef VIDEODEVICEINFO_H
#define VIDEODEVICEINFO_H

#include <QCameraFormat>
#include <QSize>
#include <QString>
#include <QVideoFrameFormat>
#include <QtGlobal>

/* Descripcion de un dispositivo de captura y de uno de sus formatos.

   De momento el backend Qt usa el id de QCameraDevice como ruta estable.
   El backend DirectShow rellenara devicePath con el DevicePath real y
   mantendra el mismo esquema de persistencia. */

struct VideoDeviceInfo
{
    QString devicePath;
    QString qtId;
    QString name;
    QString description;
    bool isDefault = false;

    bool isValid() const
    {
        return !devicePath.isEmpty();
    }
};

struct VideoFormatInfo
{    QCameraFormat cameraFormat;
    QSize resolution;
    float minFrameRate = 0.0f;
    float maxFrameRate = 0.0f;
    QVideoFrameFormat::PixelFormat pixelFormat = QVideoFrameFormat::Format_Invalid;
    QString pixelFormatName;

    bool isValid() const
    {
        return resolution.isValid() && maxFrameRate > 0.0f;
    }

    QString key() const
    {
        return QStringLiteral("%1x%2|%3|%4|%5")
            .arg(resolution.width())
            .arg(resolution.height())
            .arg(pixelFormatName)
            .arg(minFrameRate, 0, 'f', 2)
            .arg(maxFrameRate, 0, 'f', 2);
    }

    QString fpsText() const
    {
        if (maxFrameRate <= 0.0f)
            return QStringLiteral("-");

        if (qAbs(maxFrameRate - minFrameRate) < 0.5f)
            return QStringLiteral("%1 fps").arg(maxFrameRate, 0, 'f',
                                                maxFrameRate < 10.0f ? 1 : 0);

        return QStringLiteral("%1-%2 fps (máx. %3)")
            .arg(minFrameRate, 0, 'f', 0)
            .arg(maxFrameRate, 0, 'f', 0)
            .arg(maxFrameRate, 0, 'f', 0);
    }
};

struct VideoControlInfo
{
    enum Kind
    {
        VideoProcAmp,
        CameraControl
    };

    QString id;
    QString name;
    Kind kind = VideoProcAmp;
    int property = 0;
    int minimum = 0;
    int maximum = 0;
    int step = 1;
    int defaultValue = 0;
    int currentValue = 0;
    int capabilities = 0;
    bool automatic = false;
    bool autoSupported = false;
    bool manualSupported = false;
    bool readOnly = true;

    bool isValid() const
    {
        return !id.isEmpty() && !name.isEmpty()
            && maximum >= minimum && !readOnly;
    }
};

#endif // VIDEODEVICEINFO_H
