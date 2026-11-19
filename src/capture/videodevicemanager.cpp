#include "capture/videodevicemanager.h"

#include "capture/directshowcapturebackend.h"
#include "capture/ivideocapturebackend.h"
#include "capture/qtcapturebackend.h"
#include "capture/videodevicepropertiesservice.h"
#include "capture/videodevicesettingsstore.h"

#include <QDebug>
#include <QEventLoop>
#include <QTimer>

VideoDeviceManager::VideoDeviceManager(QObject *parent) : QObject(parent)
{
    m_qt = new QtCaptureBackend(this);
    m_dshow = new DirectShowCaptureBackend(this);

    auto connectBackend = [this](IVideoCaptureBackend *backend) {
        connect(backend, &IVideoCaptureBackend::frameReady, this,
                [this](const QImage &image) {
                    m_lastFrameClock.restart();
                    m_watchdogFired = false;
                    emit frameReady(image);
                });
        connect(backend, &IVideoCaptureBackend::captureStarted,
                this, &VideoDeviceManager::captureStarted);
        connect(backend, &IVideoCaptureBackend::captureStopped,
                this, &VideoDeviceManager::captureStopped);
        connect(backend, &IVideoCaptureBackend::errorOccurred,
                this, &VideoDeviceManager::errorOccurred);
    };

    connectBackend(m_qt);
    connectBackend(m_dshow);

    m_watchdog = new QTimer(this);
    m_watchdog->setInterval(2000);
    connect(m_watchdog, &QTimer::timeout, this, [this]() {
        if (!isActive() || m_watchdogFired)
            return;
        if (m_lastFrameClock.isValid() && m_lastFrameClock.elapsed() > 5000) {
            m_watchdogFired = true;
            emit errorOccurred(
                tr("La cámara lleva más de 5 segundos sin entregar fotogramas."));
        }
    });

    connect(m_qt, &IVideoCaptureBackend::formatChanged, this,
            [this](const QSize &resolution, qreal frameRate) {
                m_activeFormat = m_qt->activeFormat();
                emit formatChanged(resolution, frameRate);
            });
    connect(m_dshow, &IVideoCaptureBackend::formatChanged, this,
            [this](const QSize &resolution, qreal frameRate) {
                m_activeFormat = m_dshow->activeFormat();
                emit formatChanged(resolution, frameRate);
            });
}

VideoDeviceManager::~VideoDeviceManager() = default;

IVideoCaptureBackend *VideoDeviceManager::currentBackend() const
{
    return m_useDirectShow
        ? static_cast<IVideoCaptureBackend *>(m_dshow)
        : static_cast<IVideoCaptureBackend *>(m_qt);
}

bool VideoDeviceManager::start(const QString &devicePath, QString *error)
{
    if (devicePath.isEmpty()) {
        if (error)
            *error = tr("No hay un dispositivo de vídeo seleccionado.");
        return false;
    }

    // Nunca se dejan dos backends con la cámara abierta.
    m_qt->stop();
    m_dshow->stop();

    const VideoFormatConfig saved =
        VideoDeviceSettingsStore::instance().formatFor(devicePath);

    VideoFormatInfo requested =
        VideoDevicePropertiesService::formatFromConfig(devicePath, saved);

    if (!requested.isValid() && saved.isValid()) {
        requested.resolution = QSize(saved.width, saved.height);
        requested.minFrameRate = static_cast<float>(saved.fps);
        requested.maxFrameRate = static_cast<float>(saved.fps);
        requested.pixelFormatName = saved.pixelFormat;
    }

    if (!requested.isValid())
        requested = VideoDevicePropertiesService::defaultFormat(devicePath);

    QString directShowError;
    if (m_dshow->start(devicePath, requested, &directShowError)) {
        qInfo() << "V-ACTA: captura DirectShow" << devicePath;
        m_useDirectShow = true;
        m_backendDetails.clear();
        m_activeDevicePath = devicePath;
        m_activeFormat = m_dshow->activeFormat();
        m_lastFrameClock.restart();
        m_watchdogFired = false;
        m_watchdog->start();
        return true;
    }

    m_backendDetails = directShowError.isEmpty()
        ? QStringLiteral("DirectShow no disponible")
        : directShowError;
    if (!m_backendDetails.isEmpty()) {
        qWarning() << "V-ACTA: DirectShow no pudo iniciar la cámara:"
                   << m_backendDetails << "; se intenta Qt Multimedia.";
    }

    m_dshow->stop();
    m_useDirectShow = false;

    if (!m_qt->start(devicePath, requested, error)) {
        m_activeDevicePath.clear();
        m_activeFormat = VideoFormatInfo();
        return false;
    }

    m_activeDevicePath = devicePath;
    m_activeFormat = m_qt->activeFormat();
    m_lastFrameClock.restart();
    m_watchdogFired = false;
    m_watchdog->start();
    return true;
}

void VideoDeviceManager::restoreOldBackend(const QString &path,
                                            const VideoFormatInfo &format)
{
    if (path.isEmpty())
        return;

    IVideoCaptureBackend *backend = currentBackend();
    if (!backend)
        return;

    QString ignored;
    backend->start(path, format, &ignored);
    m_activeDevicePath = path;
    m_activeFormat = backend->activeFormat();
    m_lastFrameClock.restart();
    m_watchdogFired = false;
    m_watchdog->start();
}

bool VideoDeviceManager::applyFormat(const QString &devicePath,
                                     const VideoFormatInfo &format,
                                     QString *error)
{
    if (devicePath.isEmpty() || !format.isValid()) {
        if (error)
            *error = tr("El formato seleccionado no es válido.");
        return false;
    }

    IVideoCaptureBackend *backend = currentBackend();
    if (!backend) {
        if (error)
            *error = tr("No hay un backend de captura disponible.");
        return false;
    }

    const QString oldPath = m_activeDevicePath;
    const VideoFormatInfo oldFormat = backend->isActive()
        ? backend->activeFormat()
        : m_activeFormat;

    backend->stop();
    if (!backend->start(devicePath, format, error)) {
        if (!oldPath.isEmpty())
            restoreOldBackend(oldPath, oldFormat);
        return false;
    }

    // La captura es asincrona. No se considera aplicado hasta que el backend
    // esta activo y devuelve el formato efectivo.
    QString captureError;
    if (!backend->isActive()) {
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);

        QObject::connect(backend, &IVideoCaptureBackend::captureStarted,
                         &loop, &QEventLoop::quit);
        QObject::connect(backend, &IVideoCaptureBackend::errorOccurred,
                         &loop, [&captureError, &loop](const QString &message) {
                             captureError = message;
                             loop.quit();
                         });
        QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);

        timeout.start(5000);
        loop.exec();
    }

    if (!backend->isActive()) {
        if (error) {
            *error = captureError.isEmpty()
                ? tr("La cámara no confirmó el formato a tiempo.")
                : captureError;
        }
        if (!oldPath.isEmpty())
            restoreOldBackend(oldPath, oldFormat);
        return false;
    }

    const VideoFormatInfo actual = backend->activeFormat();
    const bool sameFormat = actual.isValid()
        && actual.resolution == format.resolution
        && qAbs(actual.maxFrameRate - format.maxFrameRate) < 0.6f
        && (format.pixelFormatName.isEmpty()
            || actual.pixelFormatName == format.pixelFormatName);

    if (!sameFormat) {
        if (error) {
            *error = tr("La cámara aplicó %1 · %2 · %3 fps, no el formato solicitado.")
                         .arg(VideoDevicePropertiesService::resolutionText(actual.resolution))
                         .arg(actual.pixelFormatName)
                         .arg(actual.maxFrameRate, 0, 'f', 0);
        }
        backend->stop();
        if (!oldPath.isEmpty())
            restoreOldBackend(oldPath, oldFormat);
        return false;
    }

    m_activeDevicePath = devicePath;
    m_activeFormat = actual;
    m_useDirectShow = (backend == static_cast<IVideoCaptureBackend *>(m_dshow));
    m_lastFrameClock.restart();
    m_watchdogFired = false;
    m_watchdog->start();

    const VideoDeviceInfo info =
        VideoDevicePropertiesService::device(devicePath);
    QString saveError;
    if (!VideoDeviceSettingsStore::instance().saveFormat(
            devicePath, info.name,
            VideoDevicePropertiesService::configFromFormat(actual), &saveError)) {
        qWarning() << "V-ACTA: no se pudo guardar la configuración del dispositivo:"
                   << saveError;
    }

    return true;
}

void VideoDeviceManager::stop()
{
    if (m_watchdog)
        m_watchdog->stop();
    m_watchdogFired = false;
    if (m_dshow)
        m_dshow->stop();
    if (m_qt)
        m_qt->stop();
    m_activeDevicePath.clear();
    m_activeFormat = VideoFormatInfo();
}

bool VideoDeviceManager::isActive() const
{
    IVideoCaptureBackend *backend = currentBackend();
    return backend && backend->isActive();
}

QString VideoDeviceManager::activeDeviceId() const
{
    IVideoCaptureBackend *backend = currentBackend();
    return backend ? backend->activeDevicePath() : QString();
}

VideoFormatInfo VideoDeviceManager::currentFormat() const
{
    IVideoCaptureBackend *backend = currentBackend();
    if (backend && backend->isActive())
        return backend->activeFormat();
    return m_activeFormat;
}

QString VideoDeviceManager::backendName() const
{
    IVideoCaptureBackend *backend = currentBackend();
    return backend ? backend->name() : QString();
}

QString VideoDeviceManager::backendDetails() const
{
    return m_backendDetails;
}

QList<VideoFormatInfo> VideoDeviceManager::formatsForDevice(
    const QString &devicePath) const
{
    if (m_useDirectShow && m_dshow
        && m_dshow->activeDevicePath() == devicePath) {
        const QList<VideoFormatInfo> native = m_dshow->formats();
        if (!native.isEmpty())
            return native;
    }

    return VideoDevicePropertiesService::formats(devicePath);
}

QList<VideoControlInfo> VideoDeviceManager::controlsForDevice(
    const QString &devicePath) const
{
    if (m_useDirectShow && m_dshow
        && m_dshow->activeDevicePath() == devicePath) {
        return m_dshow->controls();
    }

    return QList<VideoControlInfo>();
}

bool VideoDeviceManager::applyControl(const QString &devicePath,
                                      const QString &controlId, int value,
                                      bool automatic, QString *error)
{
    if (!m_useDirectShow || !m_dshow
        || m_dshow->activeDevicePath() != devicePath) {
        if (error) {
            *error = tr("Los controles de imagen requieren DirectShow y una "
                        "cámara activa.");
        }
        return false;
    }

    return m_dshow->setControl(controlId, value, automatic, error);
}
