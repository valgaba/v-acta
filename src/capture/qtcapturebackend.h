#ifndef QTCAPTUREBACKEND_H
#define QTCAPTUREBACKEND_H

#include "capture/ivideocapturebackend.h"

class VideoCapture;

/* Backend Qt Multimedia: envuelve el VideoCapture existente y mantiene el
   mismo comportamiento de captura, pero acepta un formato concreto. */

class QtCaptureBackend : public IVideoCaptureBackend
{
    Q_OBJECT

public:
    explicit QtCaptureBackend(QObject *parent = nullptr);
    ~QtCaptureBackend() override;

    QString name() const override;
    bool start(const QString &devicePath, const VideoFormatInfo &format,
               QString *error) override;
    void stop() override;
    bool isActive() const override;
    QString activeDevicePath() const override;
    VideoFormatInfo activeFormat() const override;

private:
    VideoCapture *m_capture = nullptr;
    QString m_activePath;
    VideoFormatInfo m_activeFormat;
};

#endif // QTCAPTUREBACKEND_H
