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
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>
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

    m_frameTimer = new QTimer(this);
    m_frameTimer->setTimerType(Qt::PreciseTimer);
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
        if (m_audio) {
            m_audio->stopRecording();
            m_audio->stopMonitor();
        }
        m_encoder->abort();
        cleanup();
    } else if (m_audio) {
        m_audio->stopMonitor();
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

    if (!m_audio) {
        m_audio = new AudioRecorder(this);

        connect(m_audio, &AudioRecorder::errorOccurred, this, [this](const QString &message) {
            qWarning() << "V-ACTA audio:" << message;
            QTimer::singleShot(0, this, [this]() {
                if (!m_audio)
                    return;
                m_audio->stopRecording();
                m_audio->stopMonitor();
                m_audioActive = false;
                emit audioLevelsChanged(-120.0f, -120.0f);
            });
        });

        connect(m_audio, &AudioRecorder::levelsChanged,
                this, &RecordingController::audioLevelsChanged);
    }

    const int rate = config.audio.sampleRate;
    const int channels = config.audio.channels;

    if (m_audio->isMonitoring()
        && m_monitorDeviceId == inputId
        && m_monitorSampleRate == rate
        && m_monitorChannels == channels) {
        m_audio->setVolume(config.audio.volume);
        return true;
    }

    m_audio->stopMonitor();

    QString monitorError;
    if (!m_audio->startMonitor(inputId, rate, channels, config.audio.volume, &monitorError)) {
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
    if (m_audio)
        m_audio->stopMonitor();

    m_monitorDeviceId.clear();
    m_monitorSampleRate = 0;
    m_monitorChannels = 0;
    emit audioLevelsChanged(-120.0f, -120.0f);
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

        if (!m_audio || !m_audio->startRecording(m_audioTemp, &error)) {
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
    m_pausedMs = 0;
    m_frames = 0;
    m_clock.start();

    m_frameTimer->start(qMax(1, qRound(1000.0 / m_fps)));
    m_elapsedTimer->start();

    emit started();
}

void RecordingController::togglePause()
{
    if (!m_recording)
        return;

    if (m_paused) {
        m_paused = false;
        if (m_audioActive && m_audio)
            m_audio->resumeRecording();
        m_clock.restart();
        m_frameTimer->start(qMax(1, qRound(1000.0 / m_fps)));
        emit resumed();
        return;
    }

    m_paused = true;
    m_frameTimer->stop();
    if (m_audioActive && m_audio)
        m_audio->pauseRecording();
    m_pausedMs += m_clock.elapsed();
    emit paused();
}

void RecordingController::stop()
{
    if (!m_recording)
        return;

    m_recording = false;
    m_paused = false;
    m_frameTimer->stop();
    m_elapsedTimer->stop();

    if (m_audio)
        m_audio->stopRecording();

    QString error;
    if (!m_encoder->finish(&error)) {
        cleanup();
        emit errorOccurred(error);
        return;
    }

    if (m_frames == 0) {
        cleanup();
        emit errorOccurred(tr("No se capturaron fotogramas."));
        return;
    }

    bool success = true;

    if (m_audioActive && m_audio && m_audio->hasData()) {
        success = muxAudioAndVideo(m_videoTemp, m_audioTemp, m_output, m_format, &error);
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

    cleanup();
    m_audioActive = false;

    if (!success) {
        emit errorOccurred(error);
        return;
    }

    emit stopped(m_output);
}

void RecordingController::renderFrame()
{
    if (!m_recording || m_paused)
        return;

    const QImage frame = m_composition->renderFrame(m_size);
    if (frame.isNull())
        return;

    if (m_encoder->writeFrame(frame))
        ++m_frames;
}

void RecordingController::updateElapsed()
{
    const qint64 elapsed = m_pausedMs + (m_paused ? 0 : m_clock.elapsed());
    emit elapsedChanged(elapsed);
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
                                            QString *error) const
{
    QProcess process;
    process.setProgram(ffmpegPath());
    process.setProcessChannelMode(QProcess::SeparateChannels);

    QStringList args;
    args << QStringLiteral("-hide_banner") << QStringLiteral("-loglevel")
         << QStringLiteral("error") << QStringLiteral("-y")
         << QStringLiteral("-i") << videoPath;

    const int offsetMs = SettingsManager::instance().config().audio.offsetMs;
    if (offsetMs != 0)
        args << QStringLiteral("-itsoffset")
             << QString::number(offsetMs / 1000.0, 'f', 3);

    args << QStringLiteral("-i") << audioPath
         << QStringLiteral("-c:v") << QStringLiteral("copy")
         << QStringLiteral("-c:a")
         << (format == QLatin1String("avi") ? QStringLiteral("libmp3lame")
                                            : QStringLiteral("aac"))
         << QStringLiteral("-b:a") << QStringLiteral("192k")
         << QStringLiteral("-shortest");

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
    m_frames = 0;
}
