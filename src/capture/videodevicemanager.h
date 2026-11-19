#ifndef VIDEODEVICEMANAGER_H
#define VIDEODEVICEMANAGER_H

#include "capture/videodeviceinfo.h"

#include <QElapsedTimer>
#include <QImage>
#include <QList>
#include <QObject>
#include <QString>

class DirectShowCaptureBackend;
class IVideoCaptureBackend;
class QtCaptureBackend;
class QTimer;

/* Fachada de captura de V-ACTA.

   Hoy usa QtCaptureBackend. DirectShowCaptureBackend queda preparado como
   punto de integracion, pero no se selecciona hasta validar la sonda y las
   capacidades reales del dispositivo. */

class VideoDeviceManager : public QObject
{
    Q_OBJECT

public:
    explicit VideoDeviceManager(QObject *parent = nullptr);
    ~VideoDeviceManager() override;

    bool start(const QString &devicePath, QString *error = nullptr);
    bool applyFormat(const QString &devicePath, const VideoFormatInfo &format,
                     QString *error = nullptr);
    void stop();

    bool isActive() const;
    QString activeDeviceId() const;
    VideoFormatInfo currentFormat() const;
    QString backendName() const;
    QString backendDetails() const;
    QList<VideoFormatInfo> formatsForDevice(const QString &devicePath) const;
    QList<VideoControlInfo> controlsForDevice(const QString &devicePath) const;
    bool applyControl(const QString &devicePath, const QString &controlId,
                      int value, bool automatic, QString *error = nullptr);

signals:
    void frameReady(const QImage &image);
    void captureStarted();
    void captureStopped();
    void errorOccurred(const QString &message);
    void formatChanged(const QSize &resolution, qreal frameRate);

private:
    IVideoCaptureBackend *currentBackend() const;
    void restoreOldBackend(const QString &path, const VideoFormatInfo &format);

    QtCaptureBackend *m_qt = nullptr;
    DirectShowCaptureBackend *m_dshow = nullptr;
    QString m_activeDevicePath;
    VideoFormatInfo m_activeFormat;
    QString m_backendDetails;
    bool m_useDirectShow = false;
    QElapsedTimer m_lastFrameClock;
    QTimer *m_watchdog = nullptr;
    bool m_watchdogFired = false;
};

#endif // VIDEODEVICEMANAGER_H
