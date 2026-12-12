#include "recording/recordingcontroller.h"

#include "capture/videoconfigurationservice.h"
#include "composition/compositionview.h"
#include "core/SettingsManager.h"
#include "recording/audiorecorder.h"
#include "recording/ffmpegencoder.h"
#include "recording/processwaiter.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStringList>
#include <QThread>
#include <QTimer>

namespace {

QString sanitizedPrefix(const QString &prefix)
{
    QString value = prefix.trimmed();
    if (value.isEmpty())
        value = QStringLiteral("V-ACTA");

    value.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")),
                  QStringLiteral("_"));
    return value;
}

QString quotedArgument(const QString &value)
{
    if (value.isEmpty())
        return QStringLiteral("\"\"");

    if (!value.contains(QLatin1Char(' ')) && !value.contains(QLatin1Char('\t'))
        && !value.contains(QLatin1Char('"'))) {
        return value;
    }

    return QStringLiteral("\"") + value + QStringLiteral("\"");
}

QString commandText(const QString &program, const QStringList &arguments)
{
    QStringList parts;
    parts << quotedArgument(program);
    for (const QString &argument : arguments)
        parts << quotedArgument(argument);

    return parts.join(QLatin1Char(' '));
}

QString shortened(const QString &text, int maxCharacters)
{
    const QString simplified = text.simplified();
    if (simplified.size() <= maxCharacters)
        return simplified;

    return QStringLiteral("…") + simplified.right(maxCharacters);
}

/* Duracion declarada por FFmpeg al abrir un archivo ("Duration: 00:30:00.35").
   Se usa para comprobar que el archivo final no se ha quedado truncado. */
qint64 parseDurationMs(const QString &text)
{
    static const QRegularExpression pattern(
        QStringLiteral("Duration:\\s*(\\d+):(\\d{2}):(\\d{2})\\.(\\d{2})"));
    const QRegularExpressionMatch match = pattern.match(text);
    if (!match.hasMatch())
        return -1;

    const qint64 hours = match.captured(1).toLongLong();
    const qint64 minutes = match.captured(2).toLongLong();
    const qint64 seconds = match.captured(3).toLongLong();
    const qint64 centiseconds = match.captured(4).toLongLong();

    return ((hours * 3600 + minutes * 60 + seconds) * 1000) + centiseconds * 10;
}

QString durationText(qint64 milliseconds)
{
    const qint64 totalSeconds = qMax<qint64>(0, milliseconds / 1000);

    return QStringLiteral("%1:%2:%3")
        .arg(totalSeconds / 3600)
        .arg((totalSeconds / 60) % 60, 2, 10, QLatin1Char('0'))
        .arg(totalSeconds % 60, 2, 10, QLatin1Char('0'));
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
                if (leftDb > m_audioPeakDb)
                    m_audioPeakDb = leftDb;
                if (rightDb > m_audioPeakDb)
                    m_audioPeakDb = rightDb;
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

        if (m_recording && m_audioActive) {
            // Nunca se continua una grabacion sin el audio configurado: el acta
            // quedaria incompleta y el usuario podria no notarlo.
            stopWithReason(tr("El audio se ha interrumpido: %1. La grabación se "
                              "detiene para no guardar un acta sin sonido.")
                               .arg(message));
            return;
        }

        emit warningOccurred(
            tr("La captura de audio se detuvo: %1.").arg(message));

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
        m_diagnostics.finish(QStringLiteral(
            "Grabacion abortada por cierre de la aplicacion. "
            "Se conservan los temporales para recuperacion."));
        cleanup(false, false);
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

QString RecordingController::lastFinishNotice() const
{
    return m_finishNotice;
}

bool RecordingController::lastFinishComplete() const
{
    return m_finishComplete;
}

void RecordingController::stopWithReason(const QString &reason)
{
    if (!m_recording || m_stopping)
        return;

    m_stopping = true;

    if (m_abortReason.isEmpty())
        m_abortReason = reason;

    m_diagnostics.line(QStringLiteral("PARADA POR ERROR: %1").arg(reason));
    emit warningOccurred(reason);

    // El cierre se hace fuera del manejador que ha detectado el problema.
    QTimer::singleShot(0, this, &RecordingController::stop);
}

void RecordingController::setCaptureBackendName(const QString &backendName)
{
    m_captureBackendName = backendName;
}

void RecordingController::setInputFormat(const VideoFormatInfo &format)
{
    m_inputFormat = format;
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

void RecordingController::setAudioVolume(int volume)
{
    audioSetVolume(qBound(0, volume, 100));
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
    if (m_recording || m_starting || m_stopping)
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

    const QStorageInfo storage(directory);
    if (storage.isValid() && storage.isReady()
        && storage.bytesAvailable() < 1024LL * 1024 * 1024) {
        m_starting = false;
        emit errorOccurred(
            tr("No hay espacio suficiente para iniciar una grabación. "
               "Libera al menos 1 GB en %1.")
                .arg(directory));
        return;
    }

    const VideoOutputPlan plan = VideoConfigurationService::plan(
        m_inputFormat, config.recording, m_composition->canvasSize());
    m_size = plan.resolution.isValid() ? plan.resolution
                                        : m_composition->canvasSize();
    m_fps = plan.fps;
    m_format = config.recording.format;
    if (m_format != QLatin1String("mp4") && m_format != QLatin1String("mov")
        && m_format != QLatin1String("mkv") && m_format != QLatin1String("avi")) {
        m_format = QStringLiteral("mp4");
    }

    QString codec = config.recording.codec;
    if (m_format == QLatin1String("avi") && codec != QLatin1String("mpeg4"))
        codec = QStringLiteral("mpeg4");

    m_codec = codec;

    const QString prefix = sanitizedPrefix(config.recording.fileNamePrefix);
    m_output = makeOutputPath(directory, prefix, m_format);

    const QString baseName = QFileInfo(m_output).completeBaseName();
    // El video se codifica siempre en Matroska, aunque la entrega sea MP4/MOV:
    // asi una interrupcion no deja un archivo ilegible.
    m_videoTemp = QDir(directory).filePath(
        QStringLiteral(".%1_video.mkv").arg(baseName));
    m_audioTemp = QDir(directory).filePath(
        QStringLiteral(".%1_audio.wav").arg(baseName));

    QFile::remove(m_videoTemp);
    QFile::remove(m_audioTemp);

    QString error;
    if (!m_encoder->start(ffmpeg, m_videoTemp, m_size, m_fps, codec,
                          config.recording.quality, &error)) {
        m_starting = false;
        cleanup(true, true);
        emit errorOccurred(error);
        return;
    }

    m_audioActive = false;
    if (!config.audio.inputId.isEmpty()) {
        QString monitorError;
        if (!refreshAudioMonitor(&monitorError)) {
            m_starting = false;
            m_encoder->abort();
            cleanup(true, true);
            emit errorOccurred(monitorError);
            return;
        }

        if (!audioStartRecording(m_audioTemp, &error)) {
            m_starting = false;
            m_encoder->abort();
            cleanup(true, true);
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
    m_lastStorageCheckMs = -1;
    m_storageWarned = false;
    m_stopping = false;
    m_finishNotice.clear();
    m_abortReason.clear();
    m_encoderError.clear();
    m_finishComplete = true;
    m_healthFrames = -1;
    m_healthAudioBytes = -1;
    m_healthFrameMs = 0;
    m_healthAudioMs = 0;
    m_audioPeakDb = -120.0;
    m_silenceWarned = false;
    m_lastCheckMs = -1;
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
    m_diagnostics.line(plan.entryText);
    m_diagnostics.line(plan.outputText);
    m_diagnostics.line(plan.statusText);
    if (!plan.warningText.isEmpty())
        m_diagnostics.line(QStringLiteral("AVISO de conversión: %1")
                               .arg(plan.warningText));
    m_diagnostics.line(QStringLiteral("Espacio libre al iniciar: %1 MB")
                           .arg(storage.bytesAvailable() / (1024 * 1024)));
    m_diagnostics.line(QStringLiteral("FFmpeg video: %1").arg(m_encoder->commandLine()));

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
        cleanup(true, true);
        emit errorOccurred(tr("No se pudo escribir el primer fotograma de la grabación."));
        return;
    }

    m_framesSent = 1;
    m_renderCount = 1;
    m_renderTotalUs = firstRenderUs;
    m_renderMaxUs = firstRenderUs;
    m_elapsedTimer->start();

    m_diagnostics.line(QStringLiteral("Primer fotograma escrito; contenedor de trabajo MKV"));

    // El inicio no se confirma hasta que el audio entrega muestras: si el
    // dispositivo esta desconectado o no responde, el acta saldria sin sonido.
    if (m_audioActive && !waitForFirstAudioSample(4000)) {
        m_recording = false;
        m_frameTimer->stop();
        m_elapsedTimer->stop();
        audioStopRecording();
        audioStopMonitor();
        m_audioActive = false;
        m_encoder->abort();
        m_diagnostics.finish(QStringLiteral(
            "ERROR: la entrada de audio no entrego ninguna muestra al iniciar."));
        cleanup(true, true);
        emit errorOccurred(
            tr("La entrada de audio no ha entregado ninguna muestra. La grabación "
               "no se ha iniciado para no generar un acta sin sonido."));
        return;
    }

    if (m_audioActive) {
        m_diagnostics.line(QStringLiteral("Audio confirmado: %1 Hz, %2 canales")
                               .arg(m_audio->sampleRate())
                               .arg(m_audio->channels()));
    }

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

    m_stopping = true;
    m_frameTimer->stop();
    m_elapsedTimer->stop();

    const qint64 activeUs = activeElapsedUs();
    const qint64 target = qMax<qint64>(1, (activeUs * m_fps) / 1000000);
    QString fillError;
    const bool videoComplete = fillToTarget(target, &fillError);
    if (!videoComplete)
        m_diagnostics.line(QStringLiteral("ERROR al cerrar video: %1").arg(fillError));

    m_audioStopMs = QDateTime::currentMSecsSinceEpoch();
    audioStopRecording();

    m_recording = false;
    m_paused = false;
    m_finishNotice.clear();

    emit processingChanged(true, tr("Cerrando el archivo de vídeo…"));

    // Cualquier salida de error debe retirar el aviso de "finalizando" y
    // devolver el control a la ventana principal.
    auto fail = [this](const QString &message) {
        emit processingChanged(false, QString());
        emit errorOccurred(message);
    };

    QString error;
    const bool encoderOk = m_encoder->finish(&error);
    if (!encoderOk) {
        // El codificador ha muerto, pero el Matroska escrito hasta el ultimo
        // paquete sigue siendo utilizable: se intenta cerrar la grabacion con
        // lo que haya en disco en lugar de darla por perdida.
        m_diagnostics.line(QStringLiteral("ERROR del codificador: %1").arg(error));
        m_encoderError = error;
    }

    if (m_framesSent == 0) {
        m_diagnostics.finish(QStringLiteral("ERROR: no se capturaron fotogramas. "
                                            "Temporales conservados: %1 | %2")
                                 .arg(m_videoTemp, m_audioTemp));
        cleanup(false, false);
        m_audioActive = false;
        m_stopping = false;
        fail(tr("No se capturaron fotogramas."));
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
        "tempo=%5, frames=%6, dup=%7, drop=%8, audio_peak=%9 dBFS")
        .arg(videoMs)
        .arg(audioMs)
        .arg(audioWallMs)
        .arg(offsetMs)
        .arg(audioTempo, 0, 'f', 6)
        .arg(m_framesSent)
        .arg(m_duplicatedFrames)
        .arg(m_droppedFrames)
        .arg(m_audioPeakDb, 0, 'f', 1));

    bool success = true;
    bool audioPreserved = false;
    bool complete = true;

    if (m_audioActive && m_audio && m_audio->hasData()) {
        const QFileInfo videoInfo(m_videoTemp);
        const QFileInfo audioInfo(m_audioTemp);
        const QStorageInfo outputStorage(QFileInfo(m_output).path());
        const qint64 needed = videoInfo.size() + audioInfo.size()
            + 64LL * 1024 * 1024;

        m_diagnostics.line(
            QStringLiteral("Antes de mezclar: video=%1 MB, audio=%2 MB, libre=%3 MB")
                .arg(videoInfo.size() / (1024 * 1024))
                .arg(audioInfo.size() / (1024 * 1024))
                .arg(outputStorage.bytesAvailable() / (1024 * 1024)));

        if (outputStorage.isValid() && outputStorage.isReady()
            && outputStorage.bytesAvailable() < needed) {
            error = tr("No hay espacio suficiente para finalizar el vídeo. "
                       "Se necesitan al menos %1 GB libres en %2.")
                        .arg(QString::number(needed / (1024.0 * 1024.0 * 1024.0), 'f', 1),
                             QDir::toNativeSeparators(QFileInfo(m_output).path()));
            success = false;
        } else {
            emit processingChanged(true, tr("Uniendo audio y vídeo…"));
            success = muxAudioAndVideo(m_videoTemp, m_audioTemp, m_output,
                                       m_format, offsetMs, audioTempo, videoMs,
                                       &error, &audioPreserved);
        }

        if (!success && m_format != QLatin1String("mkv")) {
            // El contenedor pedido puede rechazar los flujos. Antes de rendirse
            // se entrega el Matroska, que admite cualquier combinacion.
            const QString fallback = videoFallbackPath();
            m_diagnostics.line(
                QStringLiteral("Reintentando la mezcla en Matroska: %1").arg(fallback));

            QString secondError;
            bool secondPreserved = false;
            if (muxAudioAndVideo(m_videoTemp, m_audioTemp, fallback,
                                 QStringLiteral("mkv"), offsetMs, audioTempo,
                                 videoMs, &secondError, &secondPreserved)) {
                m_output = fallback;
                audioPreserved = secondPreserved;
                success = true;
                complete = false;
                m_finishNotice =
                    tr("No se pudo generar el formato solicitado. La grabación se "
                       "ha guardado en Matroska:\n%1")
                        .arg(QDir::toNativeSeparators(m_output));
                m_diagnostics.line(QStringLiteral(
                    "AVISO: entrega en Matroska por fallo del formato solicitado."));
                emit warningOccurred(m_finishNotice);
            } else {
                error = secondError;
            }
        }

        if (!success) {
            // Ultimo recurso: entregar el video sin audio antes que dejar al
            // usuario sin la grabacion completa.
            m_diagnostics.line(
                QStringLiteral("AVISO: la mezcla de audio ha fallado (%1). "
                               "Se entrega el video sin audio.")
                    .arg(shortened(error, 1200)));

            const QString videoOnlyTarget =
                m_format == QLatin1String("mkv") ? m_output : videoFallbackPath();

            QString notice;
            if (deliverVideoOnly(videoOnlyTarget, &audioPreserved, &notice)) {
                m_output = videoOnlyTarget;
                m_finishNotice = notice;
                success = true;
                complete = false;
                m_diagnostics.line(
                    QStringLiteral("Video entregado sin audio: %1").arg(m_output));
                emit warningOccurred(notice);
            }
        }
    } else {
        if (m_audioActive) {
            complete = false;
            m_finishNotice =
                tr("No se capturaron muestras de audio: el acta se guarda sin sonido.");
            emit warningOccurred(m_finishNotice);
        }

        // El video de trabajo siempre es Matroska; si la entrega no es MKV se
        // conserva la extension real del contenido.
        const QString target = (m_format == QLatin1String("mkv"))
            ? m_output
            : videoFallbackPath();

        QFile::remove(target);
        if (!QFile::rename(m_videoTemp, target)) {
            if (QFile::copy(m_videoTemp, target)) {
                QFile::remove(m_videoTemp);
            } else {
                error = tr("No se pudo mover el archivo de vídeo a su destino.");
                success = false;
            }
        } else {
            m_output = target;
        }
    }

    if (!success) {
        if (!m_videoTemp.isEmpty()) {
            error += tr("\nSe conservan los temporales para recuperación:\n%1\n%2")
                         .arg(m_videoTemp, m_audioTemp);
            writeRecoveryScript();
            const QFileInfo outputInfo(m_output);
            const QString scriptPath = outputInfo.path() + QLatin1Char('/')
                + outputInfo.completeBaseName() + QStringLiteral(".recuperar.cmd");
            error += tr("\n\nSe ha creado un script para recuperar la grabación:\n%1")
                         .arg(QDir::toNativeSeparators(scriptPath));
        }
        m_diagnostics.finish(QStringLiteral("ERROR de mezcla: %1").arg(error));
        cleanup(false, false);
        m_audioActive = false;
        m_stopping = false;
        m_finishComplete = false;
        fail(error);
        return;
    }

    {
        const QStorageInfo afterStorage(QFileInfo(m_output).path());
        m_diagnostics.line(QStringLiteral("Libre tras la mezcla: %1 MB")
                               .arg(afterStorage.bytesAvailable() / (1024 * 1024)));
    }

    const QFileInfo outputInfo(m_output);
    if (!outputInfo.isFile() || outputInfo.size() <= 0) {
        error = tr("El archivo final no existe o está vacío: %1").arg(m_output);
        m_diagnostics.finish(QStringLiteral("ERROR: %1").arg(error));
        cleanup(false, false);
        m_audioActive = false;
        m_stopping = false;
        m_finishComplete = false;
        fail(error);
        return;
    }

    // Comprobacion final de integridad: FFmpeg lee la cabecera del archivo y
    // declara su duracion. Si no coincide con la sesion, algo se ha perdido.
    bool finalHasAudio = false;
    const qint64 probedMs = probeDurationMs(m_output, &finalHasAudio);
    if (probedMs > 0) {
        const qint64 deltaMs = probedMs - videoMs;
        m_diagnostics.line(QStringLiteral(
            "Duracion del archivo final: %1 ms (esperada %2 ms; diferencia %3 ms); "
            "audio=%4")
            .arg(probedMs)
            .arg(videoMs)
            .arg(deltaMs)
            .arg(finalHasAudio ? QStringLiteral("si") : QStringLiteral("no")));

        if (m_audioActive && !audioPreserved && !finalHasAudio) {
            complete = false;
            m_diagnostics.line(QStringLiteral(
                "AVISO: el archivo final no contiene pista de audio."));
            if (m_finishNotice.isEmpty()) {
                m_finishNotice = tr(
                    "El archivo final no contiene pista de audio. "
                    "Revisa el archivo antes de darlo por válido.");
            }
        }

        if (qAbs(deltaMs) > 3000) {
            complete = false;
            m_diagnostics.line(QStringLiteral(
                "AVISO: la duracion final difiere de la esperada; revisa el archivo."));
            if (m_finishNotice.isEmpty()) {
                m_finishNotice = tr(
                    "La duración del archivo final (%1) no coincide con la de la "
                    "sesión (%2). Reproduce el archivo completo antes de darlo "
                    "por válido.")
                    .arg(durationText(probedMs), durationText(videoMs));
            }
        }
    } else {
        complete = false;
        m_diagnostics.line(QStringLiteral(
            "AVISO: no se pudo leer la duracion del archivo final con FFmpeg."));
        if (m_finishNotice.isEmpty()) {
            m_finishNotice = tr(
                "No se ha podido verificar la duración del archivo final. "
                "Reprodúcelo completo antes de darlo por válido.");
        }
    }

    if (m_audioActive && m_audio && m_audio->hasData() && m_audioPeakDb < -50.0) {
        // Un nivel muy bajo puede ser una sala en silencio; solo se marca
        // incompleta cuando esta practicamente en silencio digital.
        const bool silent = m_audioPeakDb < -60.0;
        if (silent)
            complete = false;

        m_diagnostics.line(QStringLiteral(
            "AVISO: audio %1 (pico %2 dBFS).")
            .arg(silent ? QStringLiteral("practicamente silencioso")
                        : QStringLiteral("con nivel muy bajo"))
            .arg(m_audioPeakDb, 0, 'f', 1));

        const QString silenceNotice = silent
            ? tr("El audio grabado es prácticamente silencioso (pico %1 dBFS). "
                 "El micrófono estaba silenciado, con volumen muy bajo o no "
                 "recibió sonido.")
                  .arg(m_audioPeakDb, 0, 'f', 1)
            : tr("El audio grabado tiene un nivel muy bajo (pico %1 dBFS). "
                 "Comprueba el micrófono y su volumen de entrada.")
                  .arg(m_audioPeakDb, 0, 'f', 1);

        m_finishNotice = m_finishNotice.isEmpty()
            ? silenceNotice
            : silenceNotice + QStringLiteral("\n\n") + m_finishNotice;
    }

    if (!m_encoderError.isEmpty()) {
        complete = false;
        const QString reason =
            tr("El codificador de vídeo falló:\n%1").arg(shortened(m_encoderError, 500));
        m_finishNotice = m_finishNotice.isEmpty() ? reason
                                                  : reason + QStringLiteral("\n\n")
                                                        + m_finishNotice;
        m_encoderError.clear();
    }

    if (!m_abortReason.isEmpty()) {
        complete = false;
        const QString reason =
            tr("Grabación detenida por un problema técnico:\n%1\n\n"
               "El archivo contiene lo grabado hasta ese momento.")
                .arg(m_abortReason);
        m_finishNotice = m_finishNotice.isEmpty() ? reason
                                                  : reason + QStringLiteral("\n\n")
                                                        + m_finishNotice;
    }

    if (!videoComplete) {
        complete = false;
        if (m_finishNotice.isEmpty()) {
            m_finishNotice = tr(
                "El codificador acumuló retraso y el vídeo puede ser más corto "
                "que la sesión.");
        }
    }

    m_diagnostics.line(QStringLiteral("Archivo final verificado: %1 MB")
                           .arg(outputInfo.size() / (1024 * 1024)));
    m_diagnostics.finish(
        QStringLiteral("Grabacion finalizada: %1%2")
            .arg(m_output,
                 complete ? QString() : QStringLiteral(" (INCOMPLETA)")));
    cleanup(true, !audioPreserved);
    m_audioActive = false;
    m_stopping = false;
    m_finishComplete = complete;
    m_abortReason.clear();

    emit processingChanged(false, QString());
    emit stopped(m_output);
}

void RecordingController::renderFrame()
{
    if (!m_recording || m_paused || m_stopping)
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

    const qint64 count = qMin<qint64>(target - m_framesSent, 3);
    for (qint64 index = 0; index < count; ++index) {
        if (!m_encoder->writeFrame(frame)) {
            ++m_droppedFrames;
            m_diagnostics.line(QStringLiteral(
                "ERROR: FFmpeg no acepto un fotograma; enviados=%1").arg(m_framesSent));
            emit frameDropped(m_droppedFrames);

            if (!m_encoder->isRunning() && !m_stopping) {
                m_stopping = true;
                m_diagnostics.line(QStringLiteral(
                    "ERROR: FFmpeg dejo de ejecutarse durante la grabacion."));
                QTimer::singleShot(0, this, &RecordingController::stop);
            } else if (m_encoder->bytesToWrite() > 128 * 1024 * 1024
                       && !m_stopping) {
                m_stopping = true;
                m_diagnostics.line(QStringLiteral(
                    "ERROR: cola de FFmpeg saturada; se cierra la grabacion "
                    "para no agotar la memoria."));
                emit warningOccurred(
                    tr("El codificador no puede seguir el ritmo. La grabación "
                       "se detendrá para cerrar el archivo de forma segura."));
                QTimer::singleShot(0, this, &RecordingController::stop);
            }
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

    if (m_lastCheckMs < 0 || elapsedMs - m_lastCheckMs >= 1000) {
        m_lastCheckMs = elapsedMs;
        checkHealth();

        // Un micro silenciado o con el volumen a cero produce datos validos
        // pero sin sonido: se avisa mientras aun se puede corregir.
        if (m_recording && m_audioActive && !m_paused && !m_silenceWarned
            && elapsedMs > 10000 && m_audioPeakDb < -50.0) {
            m_silenceWarned = true;
            m_diagnostics.line(QStringLiteral(
                "AVISO: audio casi silencioso (pico %1 dBFS).")
                .arg(m_audioPeakDb, 0, 'f', 1));
            emit warningOccurred(
                tr("No se detecta sonido en la entrada de audio (pico %1 dBFS). "
                   "Revisa el micrófono, su nivel en Windows y que no esté "
                   "silenciado.")
                    .arg(m_audioPeakDb, 0, 'f', 1));
        }
    }

    if (m_lastStorageCheckMs < 0
        || elapsedMs - m_lastStorageCheckMs >= 1000) {
        m_lastStorageCheckMs = elapsedMs;
        const QStorageInfo storage(QFileInfo(m_output).path());
        if (storage.isValid() && storage.isReady()
            && storage.bytesAvailable() < 256LL * 1024 * 1024) {
            if (!m_storageWarned) {
                m_storageWarned = true;
                m_diagnostics.line(
                    QStringLiteral("AVISO: espacio libre bajo (%1 MB). "
                                   "Se detendra la grabacion para cerrar el archivo.")
                        .arg(storage.bytesAvailable() / (1024 * 1024)));
                emit warningOccurred(
                    tr("Queda muy poco espacio en disco. La grabación se "
                       "detendrá para finalizar el archivo de forma segura."));
            }
            if (!m_stopping) {
                m_stopping = true;
                QTimer::singleShot(0, this, &RecordingController::stop);
            }
        }
    }

    const qint64 second = elapsedMs / 1000;
    if (second != m_lastLoggedSecond) {
        m_lastLoggedSecond = second;
        logProgress();

        const qint64 videoBytes = QFileInfo(m_videoTemp).size();
        const qint64 audioBytes = QFileInfo(m_audioTemp).size();
        emit storageBytesChanged(qMax<qint64>(0, videoBytes + audioBytes),
                                 elapsedMs);
    }
}

bool RecordingController::waitForFirstAudioSample(int timeoutMs)
{
    if (!m_audioActive)
        return true;

    if (m_audioStartMs >= 0)
        return true;

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);

    QObject::connect(m_audio, &AudioRecorder::firstSampleWritten,
                     &loop, &QEventLoop::quit);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);

    timeout.start(qMax(500, timeoutMs));
    loop.exec();

    return m_audioStartMs >= 0;
}

void RecordingController::checkHealth()
{
    if (!m_recording || m_paused || m_stopping)
        return;

    if (!m_encoder->isRunning()) {
        stopWithReason(
            tr("El codificador de vídeo se ha detenido. La grabación se cierra "
               "para conservar lo grabado hasta este punto."));
        return;
    }

    const qint64 nowMs = activeElapsedUs() / 1000;

    if (m_healthFrames < 0) {
        m_healthFrames = m_framesSent;
        m_healthFrameMs = nowMs;
    } else if (m_framesSent != m_healthFrames) {
        m_healthFrames = m_framesSent;
        m_healthFrameMs = nowMs;
    } else if (nowMs - m_healthFrameMs > 3000) {
        stopWithReason(
            tr("El vídeo ha dejado de avanzar: el codificador no acepta "
               "fotogramas. La grabación se detiene."));
        return;
    }

    if (!m_audioActive)
        return;

    const qint64 audioBytes = m_audio ? m_audio->dataBytes() : 0;

    if (m_healthAudioBytes < 0) {
        m_healthAudioBytes = audioBytes;
        m_healthAudioMs = nowMs;
    } else if (audioBytes != m_healthAudioBytes) {
        m_healthAudioBytes = audioBytes;
        m_healthAudioMs = nowMs;
    } else if (nowMs - m_healthAudioMs > 3000) {
        stopWithReason(
            tr("El audio ha dejado de recibirse. La grabación se detiene para no "
               "guardar un acta incompleta."));
    }
}

QString RecordingController::videoFallbackPath() const
{
    const QFileInfo info(m_output);
    const QString base = info.path() + QLatin1Char('/')
        + info.completeBaseName();

    QString path = base + QStringLiteral(".mkv");
    int suffix = 1;
    while (QFileInfo::exists(path))
        path = QStringLiteral("%1-%2.mkv").arg(base).arg(suffix++);

    return path;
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

    if (target - m_framesSent > static_cast<qint64>(m_fps) * 10) {
        if (error) {
            *error = tr("El codificador acumuló más de 10 segundos de retraso; "
                        "no se pueden duplicar fotogramas sin bloquear la interfaz.");
        }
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
        "audio_fmt=%13 audio_peak=%14 dBFS cpu=%15 % ram=%16 MB")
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
        .arg(m_audioPeakDb, 0, 'f', 1)
        .arg(resources.cpuPercent, 0, 'f', 1)
        .arg(resources.workingSetMB));
}

QSize RecordingController::outputSize() const
{
    const AppConfig config = SettingsManager::instance().config();
    const VideoOutputPlan plan = VideoConfigurationService::plan(
        m_inputFormat, config.recording, m_composition->canvasSize());
    return plan.resolution;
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

bool RecordingController::runFfmpeg(const QStringList &args, qint64 timeoutMs,
                                     QString *stderrText, int *exitCode,
                                     bool *timedOut)
{
    QProcess process;
    process.setProgram(ffmpegPath());
    process.setArguments(args);
    process.setProcessChannelMode(QProcess::SeparateChannels);
    // Sin entrada estandar: FFmpeg no puede quedarse esperando ordenes del
    // teclado ni terminar antes de tiempo al cerrarse el pipe.
    process.setStandardInputFile(QProcess::nullDevice());

    process.start();
    if (!process.waitForStarted(5000)) {
        if (stderrText)
            *stderrText = process.errorString();
        if (exitCode)
            *exitCode = -1;
        if (timedOut)
            *timedOut = false;
        return false;
    }

    bool timeoutHit = false;
    const qint64 minimumWaitMs = 5000;
    const qint64 maximumWaitMs = 1800000;
    const qint64 waitMs = qBound(minimumWaitMs, timeoutMs, maximumWaitMs);
    const bool exited = ProcessWait::waitForFinished(
        &process, static_cast<int>(waitMs), &timeoutHit);

    if (stderrText)
        *stderrText = QString::fromUtf8(process.readAllStandardError());
    if (exitCode)
        *exitCode = process.exitCode();
    if (timedOut)
        *timedOut = timeoutHit;

    const bool ok = exited && !timeoutHit
        && process.exitStatus() == QProcess::NormalExit
        && process.exitCode() == 0;

    return ok;
}

bool RecordingController::muxAudioAndVideo(const QString &videoPath, const QString &audioPath,
                                            const QString &outputPath, const QString &format,
                                            qint64 audioOffsetMs, double audioTempo,
                                            qint64 videoMs, QString *error,
                                            bool *audioPreserved)
{
    if (audioPreserved)
        *audioPreserved = false;

    if (error)
        error->clear();

    const QString partPath = outputPath + QStringLiteral(".part");
    QFile::remove(partPath);

    const QString audioCodec = format == QLatin1String("avi")
        ? QStringLiteral("libmp3lame")
        : QStringLiteral("aac");

    // El archivo se escribe como "<destino>.part" y FFmpeg no puede deducir el
    // contenedor de esa extension: se indica siempre de forma explicita.
    QString muxer = QStringLiteral("mp4");
    if (format == QLatin1String("mkv"))
        muxer = QStringLiteral("matroska");
    else if (format == QLatin1String("mov"))
        muxer = QStringLiteral("mov");
    else if (format == QLatin1String("avi"))
        muxer = QStringLiteral("avi");

    // Copiar el video de tres horas es una operacion de disco: se concede un
    // margen amplio para discos lentos o con antivirus, sin dejar el cierre
    // colgado indefinidamente.
    const qint64 minimumTimeoutMs = 300000;
    const qint64 maximumTimeoutMs = 1800000;
    const qint64 timeoutMs = qBound(minimumTimeoutMs, videoMs / 4 + 120000,
                                    maximumTimeoutMs);

    struct Attempt
    {
        QString label;
        QStringList args;
    };

    QList<Attempt> attempts;

    // 1. Mezcla con ajuste fino: desplazamiento del audio y correccion de reloj.
    {
        QStringList args;
        args << QStringLiteral("-hide_banner") << QStringLiteral("-loglevel")
             << QStringLiteral("error") << QStringLiteral("-nostdin")
             << QStringLiteral("-y")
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

        QString audioFilter = QStringLiteral("apad");
        if (!qFuzzyCompare(audioTempo, 1.0)) {
            audioFilter = QStringLiteral("atempo=%1,apad")
                              .arg(audioTempo, 0, 'f', 6);
        }

        args << QStringLiteral("-i") << audioPath
             << QStringLiteral("-map") << QStringLiteral("0:v:0")
             << QStringLiteral("-map") << QStringLiteral("1:a:0")
             << QStringLiteral("-c:v") << QStringLiteral("copy");

        // Apple y algunos reproductores exigen la etiqueta hvc1 para HEVC.
        if ((format == QLatin1String("mp4") || format == QLatin1String("mov"))
            && m_codec == QLatin1String("h265")) {
            args << QStringLiteral("-tag:v") << QStringLiteral("hvc1");
        }

        args << QStringLiteral("-c:a") << audioCodec
             << QStringLiteral("-b:a") << QStringLiteral("192k")
             << QStringLiteral("-af") << audioFilter
             << QStringLiteral("-shortest")
             << QStringLiteral("-avoid_negative_ts") << QStringLiteral("make_zero")
             << QStringLiteral("-f") << muxer
             << partPath;

        attempts.append(Attempt{tr("con ajuste de audio"), args});
    }

    // 2. Reempaquetado simple: sin desplazamiento, sin filtros y sin recorte.
    //    Es el camino con menos dependencias de FFmpeg y sirve cuando el
    //    anterior falla por metadatos o por marcas de tiempo del WAV.
    {
        QStringList args;
        args << QStringLiteral("-hide_banner") << QStringLiteral("-loglevel")
             << QStringLiteral("error") << QStringLiteral("-nostdin")
             << QStringLiteral("-y")
             << QStringLiteral("-i") << videoPath
             << QStringLiteral("-i") << audioPath
             << QStringLiteral("-map") << QStringLiteral("0:v:0")
             << QStringLiteral("-map") << QStringLiteral("1:a:0")
             << QStringLiteral("-c:v") << QStringLiteral("copy");

        if ((format == QLatin1String("mp4") || format == QLatin1String("mov"))
            && m_codec == QLatin1String("h265")) {
            args << QStringLiteral("-tag:v") << QStringLiteral("hvc1");
        }

        args << QStringLiteral("-c:a") << audioCodec
             << QStringLiteral("-b:a") << QStringLiteral("192k")
             << QStringLiteral("-f") << muxer
             << partPath;

        attempts.append(Attempt{tr("reempaquetado simple"), args});
    }

    // El archivo final se escribe sin +faststart para no duplicar la E/S al
    // cerrar una grabacion larga. El indice al final sigue siendo valido para
    // reproduccion local.
    QStringList failures;
    bool muxed = false;
    QString lastStderr;

    for (const Attempt &attempt : attempts) {
        QFile::remove(partPath);

        if (!muxed && !failures.isEmpty()) {
            // Pausa breve antes de reintentar: el antivirus o el indexador de
            // Windows pueden mantener bloqueado el archivo recien creado.
            QElapsedTimer pause;
            pause.start();
            while (pause.elapsed() < 1500)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        }

        m_diagnostics.line(QStringLiteral("Mezcla (%1): %2")
                               .arg(attempt.label,
                                    commandText(ffmpegPath(), attempt.args)));

        QString stderrText;
        int exitCode = -1;
        bool timedOut = false;
        QElapsedTimer clock;
        clock.start();
        const bool finishedOk = runFfmpeg(attempt.args, timeoutMs, &stderrText,
                                          &exitCode, &timedOut);
        const qint64 elapsedMs = clock.elapsed();

        const QFileInfo partInfo(partPath);
        const bool usable = finishedOk && partInfo.isFile() && partInfo.size() > 0;

        m_diagnostics.line(QStringLiteral(
            "  resultado: %1 (codigo=%2, tiempo=%3 ms, tamaño=%4 MB)%5")
            .arg(finishedOk ? QStringLiteral("correcto") : QStringLiteral("error"))
            .arg(exitCode)
            .arg(elapsedMs)
            .arg(partInfo.size() / (1024 * 1024))
            .arg(timedOut ? QStringLiteral(" - tiempo de espera agotado")
                          : QString()));

        if (!stderrText.trimmed().isEmpty()) {
            lastStderr = stderrText;
            m_diagnostics.line(
                QStringLiteral("  ffmpeg: %1").arg(shortened(stderrText, 1200)));
        }

        if (usable) {
            muxed = true;
            break;
        }

        QFile::remove(partPath);
        failures << tr("%1: %2")
                        .arg(attempt.label,
                             timedOut
                                 ? tr("tiempo de espera agotado")
                                 : (stderrText.trimmed().isEmpty()
                                        ? tr("FFmpeg terminó con el código %1")
                                              .arg(exitCode)
                                        : shortened(stderrText, 400)));
    }

    if (!muxed) {
        if (error) {
            if (!lastStderr.trimmed().isEmpty()) {
                *error = shortened(lastStderr, 900);
            } else {
                *error = tr("FFmpeg no pudo unir el audio con el vídeo.");
            }

            if (!failures.isEmpty())
                *error += QStringLiteral("\n\n") + failures.join(QLatin1Char('\n'));
        }
        return false;
    }

    QFile::remove(outputPath);
    if (!QFile::rename(partPath, outputPath)) {
        if (QFile::copy(partPath, outputPath)) {
            QFile::remove(partPath);
        } else {
            QFile::remove(partPath);
            if (error) {
                *error = tr("El vídeo se ha mezclado, pero no se pudo mover a su "
                            "destino:\n%1")
                             .arg(QDir::toNativeSeparators(outputPath));
            }
            return false;
        }
    }

    return true;
}

bool RecordingController::deliverVideoOnly(const QString &outputPath,
                                            bool *audioPreserved,
                                            QString *notice)
{
    if (audioPreserved)
        *audioPreserved = false;

    const QFileInfo videoInfo(m_videoTemp);
    if (!videoInfo.isFile() || videoInfo.size() <= 0)
        return false;

    QFile::remove(outputPath);
    if (!QFile::rename(m_videoTemp, outputPath)) {
        if (!QFile::copy(m_videoTemp, outputPath))
            return false;
        QFile::remove(m_videoTemp);
    }

    const bool audioKept = !m_audioTemp.isEmpty() && QFileInfo::exists(m_audioTemp);
    if (audioPreserved)
        *audioPreserved = audioKept;

    if (notice) {
        *notice = audioKept
            ? tr("El vídeo se ha guardado, pero el audio no se pudo unir a él.\n\n"
                 "El audio de la sesión se conserva en:\n%1\n\n"
                 "No borres ese archivo: permite recuperar el sonido más adelante.")
                  .arg(QDir::toNativeSeparators(m_audioTemp))
            : tr("El vídeo se ha guardado, pero el audio no se pudo unir a él.");
    }

    return true;
}

void RecordingController::writeRecoveryScript() const
{
    if (m_videoTemp.isEmpty() || m_audioTemp.isEmpty() || m_output.isEmpty())
        return;

    const QFileInfo outputInfo(m_output);
    const QString scriptPath = outputInfo.path() + QLatin1Char('/')
        + outputInfo.completeBaseName() + QStringLiteral(".recuperar.cmd");

    QString script;
    script += QStringLiteral("@echo off\r\n");
    script += QStringLiteral("rem V-ACTA: une el video y el audio conservados\r\n");
    script += QStringLiteral("rem del registro .log se puede leer el error original.\r\n");
    script += QStringLiteral("\"%1\" -hide_banner -y -i \"%2\" -i \"%3\" "
                             "-map 0:v:0 -map 1:a:0 -c:v copy -c:a aac -b:a 192k \"%4\"\r\n")
                  .arg(QDir::toNativeSeparators(ffmpegPath()),
                       QDir::toNativeSeparators(m_videoTemp),
                       QDir::toNativeSeparators(m_audioTemp),
                       QDir::toNativeSeparators(m_output));
    script += QStringLiteral("pause\r\n");

    QFile file(scriptPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write(script.toUtf8());
}

qint64 RecordingController::probeDurationMs(const QString &path, bool *hasAudio) const
{
    if (hasAudio)
        *hasAudio = false;

    QProcess process;
    process.setProgram(ffmpegPath());
    process.setArguments({QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
                          QStringLiteral("-i"), path});
    process.setProcessChannelMode(QProcess::SeparateChannels);
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();

    if (!process.waitForStarted(3000))
        return -1;

    if (!process.waitForFinished(20000)) {
        process.kill();
        process.waitForFinished(3000);
        return -1;
    }

    // FFmpeg termina con error porque solo se le pidio informacion del archivo;
    // la duracion y las pistas aparecen en la salida de diagnostico.
    const QString text = QString::fromUtf8(process.readAllStandardError());
    if (hasAudio)
        *hasAudio = text.contains(QLatin1String("Audio:"));

    return parseDurationMs(text);
}

void RecordingController::cleanup(bool removeVideoTemp, bool removeAudioTemp)
{
    if (removeVideoTemp && !m_videoTemp.isEmpty()) {
        QFile::remove(m_videoTemp);
        m_videoTemp.clear();
    }

    if (removeAudioTemp && !m_audioTemp.isEmpty()) {
        QFile::remove(m_audioTemp);
        m_audioTemp.clear();
    }

    m_lastFrame = QImage();
}
