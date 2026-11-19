#ifndef IVIDEOCAPTUREBACKEND_H
#define IVIDEOCAPTUREBACKEND_H

#include "capture/videodeviceinfo.h"

#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

/* Interfaz comun de captura.

   QtCaptureBackend es el backend activo mientras DirectShow no este validado.
   DirectShowCaptureBackend existe como punto de integracion y no abre ninguna
   camara hasta que se implemente y se comprueben sus capacidades. */

class IVideoCaptureBackend : public QObject
{
    Q_OBJECT

public:
    explicit IVideoCaptureBackend(QObject *parent = nullptr)
        : QObject(parent) {}
    ~IVideoCaptureBackend() override = default;

    virtual QString name() const = 0;
    virtual bool start(const QString &devicePath, const VideoFormatInfo &format,
                       QString *error) = 0;
    virtual void stop() = 0;
    virtual bool isActive() const = 0;
    virtual QString activeDevicePath() const = 0;
    virtual VideoFormatInfo activeFormat() const = 0;

signals:
    void frameReady(const QImage &image);
    void captureStarted();
    void captureStopped();
    void errorOccurred(const QString &message);
    void formatChanged(const QSize &resolution, qreal frameRate);
};

#endif // IVIDEOCAPTUREBACKEND_H
