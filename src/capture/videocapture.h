#ifndef VIDEOCAPTURE_H
#define VIDEOCAPTURE_H

#include <QImage>
#include <QCameraFormat>
#include <QObject>
#include <QSize>
#include <QString>

class QCamera;
class QMediaCaptureSession;
class QVideoSink;
class QVideoFrame;

/* Captura de video con Qt Multimedia.

   Envuelve QCamera, QMediaCaptureSession y QVideoSink: elige un formato
   cercano a 1920x1080 a 30 fps, entrega fotogramas como QImage y notifica
   errores para que la ventana pueda reintentar. */

class VideoCapture : public QObject
{
    Q_OBJECT

public:
    explicit VideoCapture(QObject *parent = nullptr);
    ~VideoCapture() override;

    bool start(const QString &deviceId, QString *error = nullptr);
    bool startWithFormat(const QString &deviceId, const QCameraFormat &format,
                         QString *error = nullptr);
    void stop();
    bool isActive() const;

    QString activeDeviceId() const;
    QCameraFormat currentFormat() const;

signals:
    void frameReady(const QImage &image);
    void captureStarted();
    void captureStopped();
    void errorOccurred(const QString &message);
    void formatChanged(const QSize &resolution, qreal frameRate);

private:
    void handleFrame(const QVideoFrame &frame);
    void release();

    QCamera *m_camera = nullptr;
    QMediaCaptureSession *m_session = nullptr;
    QVideoSink *m_sink = nullptr;
    QString m_deviceId;
    bool m_stopping = false;
    bool m_errorPending = false;
};

#endif // VIDEOCAPTURE_H
