#include "recording/recordingcontroller.h"

#include "composition/compositionview.h"
#include "core/SettingsManager.h"
#include "recording/audiorecorder.h"
#include "recording/ffmpegencoder.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>
#include <QThread>
#include <QTimer>

namespace {

constexpr int kMaxFramesPerSecond = 60;

QString sanitizedPrefix(const QString &prefix)
{
    QString value = prefix.trimmed();
    if (value.isEmpty())
        value = QStringLiteral("V-ACTA");

    value.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")),
                  QStringLiteral("_"));
    return value;
}

} // namespace

RecordingController::RecordingController(CompositionView *composition, QObject *parent)
    : QObject(parent), m_composition(composition)
{
    m_encoder = new FfmpegEncoder(this);

    m_audioThread = new QThread(this);
    m_audio = new AudioRecorder;
    m_audio->moveToThread(m_audioThread);

    connect(m_audioThread, &QThread::finished, m_audio, &QObject::deleteLater);
    connect(m_audio, &AudioRecorder::levelsChanged, this,
            [this](float leftDb, float rightDb) {
                emit audioLevelsChanged(leftDb, rightDb);
            },
            Qt::QueuedConnection);
    connect(m_audio, &AudioRecorder::firstSampleWritten, this, [this](qint64 epochMs) {
        if (m_recording && m_audioStartMs < 0) {
            m_audioStartMs = epochMs;
            m_diagnostics.line(QStringLiteral(
                "Primer bloque de audio; offset respecto al video=%1 ms")
                .arg(m_videoStartMs > 0 ? m_audioStartMs - m_videoStartMs : 0));
        }
    });
    connect(m_audio, &AudioRecorder::errorOccurred, this, [this](const QString &message) {
        qWarning() << "V-ACTA audio:" << message;
        m_diagnostics.line(QStringLiteral("ERROR de audio: %1").arg(message));
        QTimer::singleShot(0, this, [this]() {
            audioStopRecording();
            audioStopMonitor();
            m_audioActive = false;
            emit audioLevelsChanged(-120.0f, -120.0f);
        });
    });
    m_audioThread->start(QThread::HighPriority);

    m_frameTimer = new QTimer(this);
    m_frameTimer->setTimerType(Qt::PreciseTimer);
    m_frameTimer->setInterval(10);
    connect(m_frameTimer, &QTimer::timeout, this, &RecordingController::renderFrame);

    m_elapsedTimer = new QTimer(this);
    m_elapsedTimer->setInterval(200);
    connect(m_elapsedTimer, &QTimer::timeout, this, &RecordingController::updateElapsed);

    connect(m_encoder, &FfmpegEncoder::frameDropped,
            this, &RecordingController::frameDropped);
}

RecordingController::~RecordingController()
{
    if (m_recording) {
        m_frameTimer->stop();
        m_elapsedTimer->stop();
        audioStopRecording();
        audioStopMonitor();
        m_encoder->abort();
        m_diagnostics.finish(QStringLiteral("Grabacion abortada por cierre de la aplicacion."));
        cleanup();
    } else {
        audioStopMonitor();
    }

    if (m_audioThread) {
        m_audioThread->quit();
        m_audioThread->wait(5000);
    }
}

bool RecordingController::isRecording() const
{
    return m_recording;
}

bool RecordingController::isPaused() const
{
    return m_paused;
}

QString RecordingController::lastLogPath() const
{
    return m_diagnostics.path();
}

void RecordingController::setCaptureBackendName(const QString &backendName)
{
    m_captureBackendName = backendName;
}

bool RecordingController::isAvailable()
{
    return !ffmpegPath().isEmpty();
}

QString RecordingController::ffmpegPath()
{
    const QString appDir = QCoreApplication::applicationDirPath();

    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("tools/ffmpeg.exe")),
        QDir(appDir).filePath(QStringLiteral("../tools/ffmpeg.exe")),
        QDir(appDir).filePath(QStringLiteral("../../tools/ffmpeg.exe"))
    };

    for (const QString &candidate : candidates) {
        const QFileInfo info(candidate);
        if (info.isFile())
            return info.absoluteFilePath();
    }

    return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
}

bool RecordingController::refreshAudioMonitor(QString *error)
{
    const AppConfig config = SettingsManager::instance().config();
    const QString inputId = config.audio.inputId;

    if (inputId.isEmpty()) {
        stopAudioMonitor();
        return true;
    }

    if (m_recording)
        return true;

    const int rate = config.audio.sampleRate;
    const int channels = config.audio.channels;

    if (audioIsMonitoring()
        && m_monitorDeviceId == inputId
        && m_monitorSampleRate == rate
        && m_monitorChannels == channels) {
        audioSetVolume(config.audio.volume);
        return true;
    }

    audioStopMonitor();

    QString monitorError;
    if (!audioStartMonitor(inputId, rate, channels, config.audio.volume, &monitorError)) {
        if (error)
            *error = monitorError;
        m_monitorDeviceId.clear();
        m_monitorSampleRate = 0;
        m_monitorChannels = 0;
        emit audioLevelsChanged(-120.0f, -120.0f);
        return false;
    }

    m_monitorDeviceId = inputId;
    m_monitorSampleRate = rate;
    m_monitorChannels = channels;
    return true;
}

void RecordingController::stopAudioMonitor()
{
    audioStopMonitor();

    m_monitorDeviceId.clear();
    m_monitorSampleRate = 0;
    m_monitorChannels = 0;
    emit audioLevelsChanged(-120.0f, -120.0f);
}

bool RecordingController::audioStartMonitor(const QString &deviceId, int sampleRate,
                                             int channels, int volume, QString *error)
{
    if (!m_audio || !m_audioThread || !m_audioThread->isRunning()) {
        if (error)
            *error = tr("El hilo de audio no está disponible.");
        return false;
    }

    bool started = false;
    QString localError;

    const bool invoked = QMetaObject::invokeMethod(
        m_audio,
        [this, deviceId, sampleRate, channels, volume, &started, &localError]() {
            started = m_audio->startMonitor(deviceId, sampleRate, channels,
                                             volume, &localError);
        },
        Qt::BlockingQueuedConnection);

    if (!invoked) {
        if (error)
            *error = tr("No se pudo invocar el hilo de audio.");
        return false;
    }

    if (!started && error)
        *error = localError;
    return started;
}

void RecordingController::audioStopMonitor()
{
    if (!m_audio || !m_audioThread || !m_audioThread->isRunning())
        return;

    QMetaObject::invokeMethod(m_audio, [this]() {
        m_audio->stopMonitor();
    }, Qt::BlockingQueuedConnection);
}

bool RecordingController::audioIsMonitoring() const
{
    if (!m_audio || !m_audioThread || !m_audioThread->isRunning())
        return false;

    bool monitoring = false;
    QMetaObject::invokeMethod(m_audio, [this, &monitoring]() {
        monitoring = m_audio->isMonitoring();
    }, Qt::BlockingQueuedConnection);
    return monitoring;
}

bool RecordingController::audioStartRecording(const QString &path, QString *error)
{
    if (!m_audio || !m_audioThread || !m_audioThread->isRunning()) {
        if (error)
            *error = tr("El hilo de audio no está disponible.");
        return false;
    }

    bool started = false;
    QString localError;

    const bool invoked = QMetaObject::invokeMethod(
        m_audio,
        [this, path, &started, &localError]() {
            started = m_audio->startRecording(path, &localError);
        },
        Qt::BlockingQueuedConnection);

    if (!invoked) {
        if (error)
            *error = tr("No se pudo invocar el hilo de audio.");
        return false;
    }

    if (!started && error)
        *error = localError;
    return started;
}

void RecordingController::audioStopRecording()
{
    if (!m_audio || !m_audioThread || !m_audioThread->isRunning())
        return;

    QMetaObject::invokeMethod(m_audio, [this]() {
        m_audio->stopRecording();
    }, Qt::BlockingQueuedConnection);
}

void RecordingController::audioPauseRecording()
{
    if (!m_audio || !m_audioThread || !m_audioThread->isRunning())
        return;

    QMetaObject::invokeMethod(m_audio, [this]() {
        m_audio->pauseRecording();
    }, Qt::BlockingQueuedConnection);
}

void RecordingController::audioResumeRecording()
{
    if (!m_audio || !m_audioThread || !m_audioThread->isRunning())
        return;

    QMetaObject::invokeMethod(m_audio, [this]() {
        m_audio->resumeRecording();
    }, Qt::BlockingQueuedConnection);
}

void RecordingController::audioSetVolume(int volume)
{
    if (!m_audio || !m_audioThread || !m_audioThread->isRunning())
        return;

    QMetaObject::invokeMethod(m_audio, [this, volume]() {
        m_audio->setVolume(volume);
    }, Qt::QueuedConnection);
}

void RecordingController::start()
{
    if (m_recording || m_starting)
        return;

    m_starting = true;

    if (!m_composition) {
        m_starting = false;
        emit errorOccurred(tr("No hay lienzo de composición para grabar."));
        return;
    }

    const QString ffmpeg = ffmpegPath();
    if (ffmpeg.isEmpty()) {
        m_starting = false;
        emit errorOccurred(tr("No se encontró ffmpeg.exe en tools/."));
        return;
    }

    const AppConfig config = SettingsManager::instance().config();

    QString directory = config.recording.directory.trimmed();
    if (directory.isEmpty())
        directory = QDir::homePath();
    if (!QDir().mkpath(directory)) {
        m_starting = false;
        emit errorOccurred(tr("No se pudo crear la carpeta de grabaciones:\n%1").arg(directory));
        return;
    }

    m_size = outputSize();
    m_fps = qBound(1, config.recording.fps, kMaxFramesPerSecond);
    m_format = config.recording.format;
    if (m_format != QLatin1String("mp4") && m_format != QLatin1String("mov")
        && m_format != QLatin1String("mkv") && m_format != QLatin1String("avi")) {
        m_format = QStringLiteral("mp4");
    }

    QString codec = config.recording.codec;
    if (m_format == QLatin1String("avi") && codec != QLatin1String("mpeg4"))
        codec = QStringLiteral("mpeg4");

    const QString prefix = sanitizedPrefix(config.recording.fileNamePrefix);
    m_output = makeOutputPath(directory, prefix, m_format);

    const QString baseName = QFileInfo(m_output).completeBaseName();
    m_videoTemp = QDir(directory).filePath(
        QStringLiteral(".%1_video.%2").arg(baseName).arg(m_format));
    m_audioTemp = QDir(directory).filePath(
        QStringLiteral(".%1_audio.wav").arg(baseName));

    QFile::remove(m_videoTemp);
    QFile::remove(m_audioTemp);

    QString error;
    if (!m_encoder->start(ffmpeg, m_videoTemp, m_size, m_fps, m_format, codec,
                          config.recording.quality, &error)) {
        m_starting = false;
        cleanup();
        emit errorOccurred(error);
        return;
    }

    m_audioActive = false;
    if (!config.audio.inputId.isEmpty()) {
        QString monitorError;
        if (!refreshAudioMonitor(&monitorError)) {
            m_starting = false;
            m_encoder->abort();
            cleanup();
            emit errorOccurred(monitorError);
            return;
        }

        if (!audioStartRecording(m_audioTemp, &error)) {
            m_starting = false;
            m_encoder->abort();
            cleanup();
            emit errorOccurred(error);
            return;
        }

        m_audioActive = true;
    }

    m_starting = false;
    m_recording = true;
    m_paused = false;
    m_pausedUs = 0;
    m_framesSent = 0;
    m_duplicatedFrames = 0;
    m_droppedFrames = 0;
    m_renderCount = 0;
    m_renderTotalUs = 0;
    m_renderMaxUs = 0;
    m_lastLoggedSecond = -1;
    m_audioStartMs = -1;
    m_audioStopMs = -1;
    m_videoStartMs = QDateTime::currentMSecsSinceEpoch();
    m_lastFrame = QImage();

    const QString logPath = QFileInfo(m_output).path() + QLatin1Char('/')
        + QFileInfo(m_output).completeBaseName() + QStringLiteral(".log");
    const QString header = QStringLiteral(
        "Dispositivo: %1\nBackend: %2\nSalida: %3\nResolucion: %4x%5\nFPS: %6\n"
        "Formato: %7\nCodec: %8\nAudio: %9")
        .arg(config.video.deviceName)
        .arg(m_captureBackendName.isEmpty()
                 ? QStringLiteral("sin determinar")
                 : m_captureBackendName)
        .arg(m_output)
        .arg(m_size.width())
        .arg(m_size.height())
        .arg(m_fps)
        .arg(m_format)
        .arg(codec)
        .arg(config.audio.inputId.isEmpty()
                 ? QStringLiteral("sin audio")
                 : config.audio.inputName);
    m_diagnostics.start(logPath, header);

    m_clock.start();
    m_frameTimer->start(10);

    QElapsedTimer firstRenderClock;
    firstRenderClock.start();
    m_lastFrame = m_composition->renderFrame(m_size);
    const qint64 firstRenderUs = firstRenderClock.nsecsElapsed() / 1000;

    if (m_lastFrame.isNull() || !m_encoder->writeFrame(m_lastFrame)) {
        m_recording = false;
        m_frameTimer->stop();
        audioStopRecording();
        m_encoder->abort();
        m_audioActive = false;
        m_diagnostics.finish(QStringLiteral("ERROR: no se pudo escribir el primer fotograma."));
        cleanup();
        emit errorOccurred(tr("No se pudo escribir el primer fotograma de la grabación."));
        return;
    }

    m_framesSent = 1;
    m_renderCount = 1;
    m_renderTotalUs = firstRenderUs;
    m_renderMaxUs = firstRenderUs;
    m_elapsedTimer->start();

    m_diagnostics.line(QStringLiteral("Primer fotograma escrito; audio pendiente"));
    emit started();
}

void RecordingController::togglePause()
{
    if (!m_recording)
        return;

    if (m_paused) {
        m_paused = false;
        m_clock.restart();
        if (m_audioActive)
            audioResumeRecording();
        m_frameTimer->start(10);
        m_diagnostics.line(QStringLiteral("Reanudacion; fotogramas=%1").arg(m_framesSent));
        emit resumed();
        return;
    }

    const qint64 activeUs = activeElapsedUs();
    const qint64 target = qMax<qint64>(1, (activeUs * m_fps) / 1000000 + 1);
    QString fillError;
    if (!fillToTarget(target, &fillError))
        m_diagnostics.line(QStringLiteral("ERROR al rellenar pausa: %1").arg(fillError));

    m_pausedUs = activeUs;
    m_paused = true;
    m_frameTimer->stop();
    if (m_audioActive)
        audioPauseRecording();

    m_diagnostics.line(QStringLiteral("Pausa en %1 ms; fotogramas=%2")
                           .arg(activeUs / 1000)
                           .arg(m_framesSent));
    emit paused();
}

void RecordingController::stop()
{
    if (!m_recording)
        return;

    m_frameTimer->stop();
    m_elapsedTimer->stop();

    const qint64 activeUs = activeElapsedUs();
    const qint64 target = qMax<qint64>(1, (activeUs * m_fps) / 1000000);
    QString fillError;
    if (!fillToTarget(target, &fillError))
        m_diagnostics.line(QStringLiteral("ERROR al cerrar video: %1").arg(fillError));

    m_audioStopMs = QDateTime::currentMSecsSinceEpoch();
    audioStopRecording();

    m_recording = false;
    m_paused = false;

    QString error;
    if (!m_encoder->finish(&error)) {
        m_diagnostics.finish(QStringLiteral("ERROR de FFmpeg: %1").arg(error));
        cleanup();
        m_audioActive = false;
        emit errorOccurred(error);
        return;
    }

    if (m_framesSent == 0) {
        m_diagnostics.finish(QStringLiteral("ERROR: no se capturaron fotogramas."));
        cleanup();
        m_audioActive = false;
        emit errorOccurred(tr("No se capturaron fotogramas."));
        return;
    }

    qint64 offsetMs = 0;
    if (m_audioStartMs > 0 && m_videoStartMs > 0)
        offsetMs = m_audioStartMs - m_videoStartMs;
    offsetMs += SettingsManager::instance().config().audio.offsetMs;

    double audioTempo = 1.0;
    qint64 audioMs = m_audio && m_audio->hasData() ? m_audio->durationMs() : 0;
    qint64 audioWallMs = 0;
    if (m_audioStartMs > 0 && m_audioStopMs > 0)
        audioWallMs = m_audioStopMs - m_audioStartMs;

    const qint64 videoMs = (m_framesSent * 1000) / m_fps;
    qint64 desiredAudioMs = videoMs - qMax<qint64>(0, offsetMs);
    if (desiredAudioMs <= 0)
        desiredAudioMs = videoMs;

    if (audioMs > 0 && desiredAudioMs > 0) {
        const qint64 deltaMs = desiredAudioMs - audioMs;
        if (qAbs(deltaMs) > 80) {
            const double ratio = static_cast<double>(audioMs)
                / static_cast<double>(desiredAudioMs);
            if (ratio > 0.9 && ratio < 1.1) {
                audioTempo = ratio;
                m_diagnostics.line(QStringLiteral(
                    "Correccion de reloj de audio: samples=%1 ms wall=%2 ms "
                    "video=%3 ms desired=%4 ms tempo=%5")
                    .arg(audioMs)
                    .arg(audioWallMs)
                    .arg(videoMs)
                    .arg(desiredAudioMs)
                    .arg(audioTempo, 0, 'f', 6));
            } else {
                m_diagnostics.line(QStringLiteral(
                    "AVISO: desfase de audio fuera de rango (samples=%1 ms, "
                    "desired=%2 ms, ratio=%3); no se aplica atempo.")
                    .arg(audioMs)
                    .arg(desiredAudioMs)
                    .arg(ratio, 0, 'f', 6));
            }
        }
    }

    m_diagnostics.line(QStringLiteral(
        "Cierre: video=%1 ms, audio=%2 ms, audio_wall=%3 ms, offset=%4 ms, "
        "tempo=%5, frames=%6, dup=%7, drop=%8")
        .arg(videoMs)
        .arg(audioMs)
        .arg(audioWallMs)
        .arg(offsetMs)
        .arg(audioTempo, 0, 'f', 6)
        .arg(m_framesSent)
        .arg(m_duplicatedFrames)
        .arg(m_droppedFrames));

    bool success = true;

    if (m_audioActive && m_audio && m_audio->hasData()) {
        success = muxAudioAndVideo(m_videoTemp, m_audioTemp, m_output, m_format,
                                   offsetMs, audioTempo, &error);
        if (!success)
            QFile::remove(m_output);
    } else {
        QFile::remove(m_output);
        if (!QFile::rename(m_videoTemp, m_output)) {
            if (QFile::copy(m_videoTemp, m_output)) {
                QFile::remove(m_videoTemp);
            } else {
                error = tr("No se pudo mover el archivo de vídeo a su destino.");
                success = false;
            }
        }
    }

    if (!success) {
        m_diagnostics.finish(QStringLiteral("ERROR de mezcla: %1").arg(error));
        cleanup();
        m_audioActive = false;
        emit errorOccurred(error);
        return;
    }

    m_diagnostics.finish(QStringLiteral("Grabacion finalizada: %1").arg(m_output));
    cleanup();
    m_audioActive = false;

    emit stopped(m_output);
}

void RecordingController::renderFrame()
{
    if (!m_recording || m_paused)
        return;

    const qint64 target = targetFrames(true);
    if (m_framesSent >= target)
        return;

    QElapsedTimer renderClock;
    renderClock.start();

    QImage frame = m_composition->renderFrame(m_size);
    const qint64 renderUs = renderClock.nsecsElapsed() / 1000;

    if (frame.isNull()) {
        m_diagnostics.line(QStringLiteral("ERROR: renderFrame devolvio una imagen nula."));
        return;
    }

    m_lastFrame = frame;
    ++m_renderCount;
    m_renderTotalUs += renderUs;
    if (renderUs > m_renderMaxUs)
        m_renderMaxUs = renderUs;

    const qint64 count = target - m_framesSent;
    for (qint64 index = 0; index < count; ++index) {
        if (!m_encoder->writeFrame(frame)) {
            ++m_droppedFrames;
            m_diagnostics.line(QStringLiteral(
                "ERROR: FFmpeg no acepto un fotograma; enviados=%1").arg(m_framesSent));
            emit frameDropped(m_droppedFrames);
            break;
        }

        ++m_framesSent;
        if (index > 0)
            ++m_duplicatedFrames;
    }
}

void RecordingController::updateElapsed()
{
    const qint64 elapsedMs = activeElapsedUs() / 1000;
    emit elapsedChanged(elapsedMs);

    const qint64 second = elapsedMs / 1000;
    if (second != m_lastLoggedSecond) {
        m_lastLoggedSecond = second;
        logProgress();
    }
}

qint64 RecordingController::activeElapsedUs() const
{
    return m_pausedUs + (m_paused ? 0 : m_clock.nsecsElapsed() / 1000);
}

qint64 RecordingController::targetFrames(bool includeCurrent) const
{
    const qint64 elapsed = activeElapsedUs();
    qint64 target = (elapsed * m_fps) / 1000000;
    if (includeCurrent)
        ++target;
    return qMax<qint64>(1, target);
}

bool RecordingController::fillToTarget(qint64 target, QString *error)
{
    if (m_lastFrame.isNull()) {
        if (error)
            *error = tr("No hay un fotograma válido para completar la grabación.");
        return false;
    }

    while (m_framesSent < target) {
        if (!m_encoder->writeFrame(m_lastFrame)) {
            ++m_droppedFrames;
            if (error)
                *error = tr("FFmpeg dejó de aceptar fotogramas.");
            return false;
        }

        ++m_framesSent;
        ++m_duplicatedFrames;
    }

    return true;
}

void RecordingController::logProgress()
{
    if (!m_diagnostics.isOpen())
        return;

    const qint64 renderAvgUs = m_renderCount > 0 ? m_renderTotalUs / m_renderCount : 0;
    const RecordingDiagnostics::ResourceUsage resources = m_diagnostics.sampleResources();

    m_diagnostics.line(QStringLiteral(
        "t=%1 ms due=%2 sent=%3 dup=%4 drop=%5 render_avg=%6 ms render_max=%7 ms "
        "queue=%8 bytes backpressure=%9 audio=%10 ms audio_rate=%11 audio_ch=%12 "
        "audio_fmt=%13 cpu=%14 % ram=%15 MB")
        .arg(activeElapsedUs() / 1000)
        .arg(targetFrames(true))
        .arg(m_framesSent)
        .arg(m_duplicatedFrames)
        .arg(m_droppedFrames)
        .arg(renderAvgUs / 1000.0, 0, 'f', 2)
        .arg(m_renderMaxUs / 1000.0, 0, 'f', 2)
        .arg(m_encoder->bytesToWrite())
        .arg(m_encoder->backpressureWaits())
        .arg(m_audio ? m_audio->durationMs() : 0)
        .arg(m_audio ? m_audio->sampleRate() : 0)
        .arg(m_audio ? m_audio->channels() : 0)
        .arg(m_audio ? m_audio->sampleFormatName() : QStringLiteral("-"))
        .arg(resources.cpuPercent, 0, 'f', 1)
        .arg(resources.workingSetMB));
}

QSize RecordingController::outputSize() const
{
    QSize size = m_composition->canvasSize();
    const QString value = SettingsManager::instance().config().recording.resolution;

    if (value != QLatin1String("original")) {
        const QStringList parts = value.split(QLatin1Char('x'));
        if (parts.size() == 2) {
            const QSize parsed(parts.at(0).toInt(), parts.at(1).toInt());
            if (parsed.isValid() && !parsed.isEmpty())
                size = parsed;
        }
    }

    size.setWidth(qMax(16, size.width() & ~1));
    size.setHeight(qMax(16, size.height() & ~1));
    return size;
}

QString RecordingController::makeOutputPath(const QString &directory, const QString &prefix,
                                            const QString &extension) const
{
    const QString stamp = QDateTime::currentDateTime()
                              .toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
    const QString base = QStringLiteral("%1_%2").arg(prefix, stamp);

    QString path = QDir(directory).filePath(QStringLiteral("%1.%2").arg(base, extension));
    int suffix = 1;
    while (QFileInfo::exists(path)) {
        path = QDir(directory).filePath(
            QStringLiteral("%1-%2.%3").arg(base).arg(suffix++).arg(extension));
    }

    return path;
}

bool RecordingController::muxAudioAndVideo(const QString &videoPath, const QString &audioPath,
                                            const QString &outputPath, const QString &format,
                                            qint64 audioOffsetMs, double audioTempo,
                                            QString *error) const
{
    QProcess process;
    process.setProgram(ffmpegPath());
    process.setProcessChannelMode(QProcess::SeparateChannels);

    QString audioFilter = QStringLiteral("apad");
    if (!qFuzzyCompare(audioTempo, 1.0)) {
        audioFilter = QStringLiteral("atempo=%1,apad")
                          .arg(audioTempo, 0, 'f', 6);
    }

    QStringList args;
    args << QStringLiteral("-hide_banner") << QStringLiteral("-loglevel")
         << QStringLiteral("error") << QStringLiteral("-y")
         << QStringLiteral("-fflags") << QStringLiteral("+genpts")
         << QStringLiteral("-i") << videoPath;

    // offset positivo: el audio empieza despues del video -> retrasarlo.
    // offset negativo: el audio empieza antes -> recortar el principio.
    if (audioOffsetMs > 0) {
        args << QStringLiteral("-itsoffset")
             << QString::number(audioOffsetMs / 1000.0, 'f', 3);
    } else if (audioOffsetMs < 0) {
        args << QStringLiteral("-ss")
             << QString::number(-audioOffsetMs / 1000.0, 'f', 3);
    }

    args << QStringLiteral("-i") << audioPath
         << QStringLiteral("-map") << QStringLiteral("0:v:0")
         << QStringLiteral("-map") << QStringLiteral("1:a:0")
         << QStringLiteral("-c:v") << QStringLiteral("copy")
         << QStringLiteral("-c:a")
         << (format == QLatin1String("avi") ? QStringLiteral("libmp3lame")
                                            : QStringLiteral("aac"))
         << QStringLiteral("-b:a") << QStringLiteral("192k")
         << QStringLiteral("-af") << audioFilter
         << QStringLiteral("-shortest")
         << QStringLiteral("-avoid_negative_ts") << QStringLiteral("make_zero");

    if (format == QLatin1String("mp4") || format == QLatin1String("mov"))
        args << QStringLiteral("-movflags") << QStringLiteral("+faststart");

    args << outputPath;
    process.setArguments(args);
    process.start();

    if (!process.waitForStarted(5000)) {
        if (error)
            *error = tr("No se pudo iniciar FFmpeg para mezclar el audio.");
        return false;
    }

    if (!process.waitForFinished(60000)) {
        if (error)
            *error = tr("FFmpeg no terminó de mezclar el audio a tiempo.");
        process.kill();
        process.waitForFinished(3000);
        return false;
    }

    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (error) {
            const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
            *error = stderrText.isEmpty()
                ? tr("No se pudo mezclar el audio con el vídeo.")
                : stderrText;
        }
        return false;
    }

    return true;
}

void RecordingController::cleanup()
{
    if (!m_videoTemp.isEmpty())
        QFile::remove(m_videoTemp);
    if (!m_audioTemp.isEmpty())
        QFile::remove(m_audioTemp);

    m_videoTemp.clear();
    m_audioTemp.clear();
    m_lastFrame = QImage();
}
