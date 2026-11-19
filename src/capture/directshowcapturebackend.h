#ifndef DIRECTSHOWCAPTUREBACKEND_H
#define DIRECTSHOWCAPTUREBACKEND_H

#include "capture/ivideocapturebackend.h"

#include <QList>
#include <atomic>
#include <memory>

class DirectShowCaptureBackendPrivate;

/* Backend de captura DirectShow.

   En esta etapa implementa la captura real, la seleccion de dispositivo y el
   formato de video. La pagina del fabricante y los controles de imagen se
   anadiran sobre esta misma base. */

class DirectShowCaptureBackend : public IVideoCaptureBackend
{
    Q_OBJECT

public:
    explicit DirectShowCaptureBackend(QObject *parent = nullptr);
    ~DirectShowCaptureBackend() override;

    QString name() const override;
    bool start(const QString &devicePath, const VideoFormatInfo &format,
               QString *error) override;
    void stop() override;
    bool isActive() const override;
    QString activeDevicePath() const override;
    VideoFormatInfo activeFormat() const override;
    QList<VideoFormatInfo> formats() const;
    QList<VideoControlInfo> controls() const;
    bool setControl(const QString &id, int value, bool automatic,
                    QString *error);

    void deliverFrame(const QImage &image, quint64 generation);

private:
    friend class DirectShowCaptureBackendPrivate;

    std::unique_ptr<DirectShowCaptureBackendPrivate> d;
    std::atomic<int> m_pendingFrames{0};
    std::atomic<quint64> m_generation{0};
};

#endif // DIRECTSHOWCAPTUREBACKEND_H
