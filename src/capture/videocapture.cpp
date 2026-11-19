#include "capture/videocapture.h"

#include <QCamera>
#include <QCameraDevice>
#include <QCameraFormat>
#include <QList>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QMetaObject>
#include <QVideoFrame>
#include <QVideoSink>

#include <limits>

namespace {

QCameraFormat chooseFormat(const QCameraDevice &device)
{
    const QList<QCameraFormat> formats = device.videoFormats();

    QCameraFormat best;
    int bestScore = std::numeric_limits<int>::max();

    for (const QCameraFormat &format : formats) {
        const QSize resolution = format.resolution();
        if (resolution.isEmpty())
            continue;

        int score = qAbs(resolution.width() - 1920) + qAbs(resolution.height() - 1080);

        if (resolution.width() * 9 == resolution.height() * 16)
            score -= 150;
        if (format.maxFrameRate() < 29.0f)
            score += 500;
        if (format.minFrameRate() > 31.0f)
            score += 250;

        if (score < bestScore) {
            bestScore = score;
            best = format;
        }
    }

    return best;
}

} // namespace

VideoCapture::VideoCapture(QObject *parent) : QObject(parent) {}

VideoCapture::~VideoCapture()
{
    release();
}

bool VideoCapture::start(const QString &deviceId, QString *error)
{
    release();

    QCameraDevice device;
    const QList<QCameraDevice> cameras = QMediaDevices::videoInputs();
    for (const QCameraDevice &candidate : cameras) {
        if (QString::fromUtf8(candidate.id()) == deviceId) {
            device = candidate;
            break;
        }
    }

    if (device.isNull()) {
        if (error)
            *error = tr("No se encontró la cámara seleccionada.");
        return false;
    }

    return startWithFormat(deviceId, chooseFormat(device), error);
}

bool VideoCapture::startWithFormat(const QString &deviceId, const QCameraFormat &format,
                                   QString *error)
{
    release();

    QCameraDevice device;
    const QList<QCameraDevice> cameras = QMediaDevices::videoInputs();
    for (const QCameraDevice &candidate : cameras) {
        if (QString::fromUtf8(candidate.id()) == deviceId) {
            device = candidate;
            break;
        }
    }

    if (device.isNull()) {
        if (error)
            *error = tr("No se encontró la cámara seleccionada.");
        return false;
    }

    m_deviceId = deviceId;

    m_camera = new QCamera(device, this);
    m_session = new QMediaCaptureSession(this);
    m_sink = new QVideoSink(this);

    m_session->setCamera(m_camera);
    m_session->setVideoSink(m_sink);

    QCameraFormat selected = format;
    if (selected.isNull() || !device.videoFormats().contains(selected))
        selected = chooseFormat(device);
    if (!selected.isNull())
        m_camera->setCameraFormat(selected);

    connect(m_sink, &QVideoSink::videoFrameChanged, this, &VideoCapture::handleFrame);

    connect(m_camera, &QCamera::errorOccurred, this,
            [this](QCamera::Error, const QString &message) {
                if (m_stopping || m_errorPending)
                    return;

                m_errorPending = true;
                const QString text = message.isEmpty()
                                         ? tr("No se pudo iniciar la captura de vídeo.")
                                         : message;

                // Se entrega en el siguiente ciclo de eventos para que la ventana
                // pueda detener y recrear la camara sin destruirla dentro de su
                // propia senal.
                QMetaObject::invokeMethod(this, [this, text]() {
                    m_errorPending = false;
                    emit errorOccurred(text);
                }, Qt::QueuedConnection);
            });

    connect(m_camera, &QCamera::activeChanged, this, [this](bool active) {
        if (active) {
            const QCameraFormat current = m_camera->cameraFormat();
            if (!current.isNull())
                emit formatChanged(current.resolution(), current.maxFrameRate());
            emit captureStarted();
        } else if (!m_stopping) {
            emit captureStopped();
        }
    });

    m_camera->start();
    return true;
}

void VideoCapture::stop()
{
    release();
    m_deviceId.clear();
}

bool VideoCapture::isActive() const
{
    return m_camera && m_camera->isActive();
}

QString VideoCapture::activeDeviceId() const
{
    return m_deviceId;
}

QCameraFormat VideoCapture::currentFormat() const
{
    return m_camera ? m_camera->cameraFormat() : QCameraFormat();
}

void VideoCapture::handleFrame(const QVideoFrame &frame)
{
    if (m_stopping || !m_camera || !m_camera->isActive())
        return;

    if (!frame.isValid())
        return;

    const QImage image = frame.toImage();
    if (!image.isNull())
        emit frameReady(image);
}

void VideoCapture::release()
{
    m_stopping = true;

    if (m_camera)
        m_camera->stop();

    if (m_session) {
        m_session->setVideoSink(nullptr);
        m_session->setCamera(nullptr);
    }

    delete m_session;
    m_session = nullptr;

    delete m_sink;
    m_sink = nullptr;

    delete m_camera;
    m_camera = nullptr;

    m_stopping = false;
    m_errorPending = false;
}
