#include "capture/qtcapturebackend.h"

#include "capture/videocapture.h"
#include "capture/videodevicepropertiesservice.h"

#include <QCameraFormat>

QtCaptureBackend::QtCaptureBackend(QObject *parent)
    : IVideoCaptureBackend(parent)
{
    m_capture = new VideoCapture(this);

    connect(m_capture, &VideoCapture::frameReady,
            this, &IVideoCaptureBackend::frameReady);
    connect(m_capture, &VideoCapture::captureStarted,
            this, &IVideoCaptureBackend::captureStarted);
    connect(m_capture, &VideoCapture::captureStopped,
            this, &IVideoCaptureBackend::captureStopped);
    connect(m_capture, &VideoCapture::errorOccurred,
            this, &IVideoCaptureBackend::errorOccurred);
    connect(m_capture, &VideoCapture::formatChanged,
            this, &IVideoCaptureBackend::formatChanged);
}

QtCaptureBackend::~QtCaptureBackend() = default;

QString QtCaptureBackend::name() const
{
    return QStringLiteral("Qt Multimedia");
}

bool QtCaptureBackend::start(const QString &devicePath, const VideoFormatInfo &format,
                             QString *error)
{
    if (!m_capture) {
        if (error)
            *error = tr("No hay backend Qt disponible.");
        return false;
    }

    bool started = false;
    if (format.isValid()) {
        QCameraFormat cameraFormat = format.cameraFormat;
        if (cameraFormat.isNull()) {
            cameraFormat =
                VideoDevicePropertiesService::cameraFormatFor(devicePath, format);
        }

        if (cameraFormat.isNull()) {
            if (error) {
                *error = tr("Qt Multimedia no expone ese formato para la cámara.");
            }
            return false;
        }

        started = m_capture->startWithFormat(devicePath, cameraFormat, error);
    } else {
        started = m_capture->start(devicePath, error);
    }

    if (started) {
        m_activePath = devicePath;
        m_activeFormat = format;
    }

    return started;
}

void QtCaptureBackend::stop()
{
    if (m_capture)
        m_capture->stop();
    m_activePath.clear();
}

bool QtCaptureBackend::isActive() const
{
    return m_capture && m_capture->isActive();
}

QString QtCaptureBackend::activeDevicePath() const
{
    return m_activePath;
}

VideoFormatInfo QtCaptureBackend::activeFormat() const
{
    if (m_capture && m_capture->isActive()) {
        const QCameraFormat current = m_capture->currentFormat();
        if (current.isNull())
            return VideoFormatInfo();

        VideoFormatInfo info;
        info.cameraFormat = current;
        info.resolution = current.resolution();
        info.minFrameRate = current.minFrameRate();
        info.maxFrameRate = current.maxFrameRate();
        info.pixelFormat = current.pixelFormat();
        info.pixelFormatName =
            VideoDevicePropertiesService::pixelFormatName(info.pixelFormat);
        return info;
    }

    return m_activeFormat;
}
