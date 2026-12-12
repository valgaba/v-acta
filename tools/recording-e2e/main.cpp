#include <QApplication>
#include <QAudioDevice>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMediaDevices>
#include <QProcess>
#include <QRegularExpression>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>

#include "composition/compositionview.h"
#include "core/SettingsManager.h"
#include "recording/recordingcontroller.h"

#include <cstdio>

namespace {

int g_failures = 0;
int g_passes = 0;

void check(bool ok, const QString &what, const QString &detail = QString())
{
    if (ok) {
        ++g_passes;
        std::printf("PASS  %s\n", qPrintable(what));
    } else {
        ++g_failures;
        std::printf("FAIL  %s%s%s\n", qPrintable(what),
                    detail.isEmpty() ? "" : " -> ", qPrintable(detail));
    }
    std::fflush(stdout);
}

void waitMs(int milliseconds)
{
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(milliseconds);
    loop.exec();
}

qint64 parseDurationMs(const QString &text)
{
    static const QRegularExpression pattern(
        QStringLiteral("Duration:\\s*(\\d+):(\\d{2}):(\\d{2})\\.(\\d{2})"));
    const QRegularExpressionMatch match = pattern.match(text);
    if (!match.hasMatch())
        return -1;

    return ((match.captured(1).toLongLong() * 3600
             + match.captured(2).toLongLong() * 60
             + match.captured(3).toLongLong()) * 1000)
        + match.captured(4).toLongLong() * 10;
}

struct Probe
{
    qint64 durationMs = -1;
    bool hasVideo = false;
    bool hasAudio = false;
};

Probe probeFile(const QString &path)
{
    Probe probe;

    QProcess process;
    process.setProgram(RecordingController::ffmpegPath());
    process.setArguments({QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
                          QStringLiteral("-i"), path});
    process.setProcessChannelMode(QProcess::SeparateChannels);
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();

    if (!process.waitForStarted(5000))
        return probe;
    if (!process.waitForFinished(30000)) {
        process.kill();
        process.waitForFinished(3000);
        return probe;
    }

    const QString text = QString::fromUtf8(process.readAllStandardError());
    probe.durationMs = parseDurationMs(text);
    probe.hasVideo = text.contains(QLatin1String("Video:"));
    probe.hasAudio = text.contains(QLatin1String("Audio:"));
    return probe;
}

struct Result
{
    QString path;
    QString error;
    bool complete = false;
};

/* Graba durante "milliseconds" con el controlador real y devuelve el archivo. */
Result record(RecordingController &controller, int milliseconds)
{
    Result result;

    QObject::connect(&controller, &RecordingController::stopped,
                     [&result](const QString &path) { result.path = path; });
    QObject::connect(&controller, &RecordingController::errorOccurred,
                     [&result](const QString &message) {
                         if (result.error.isEmpty())
                             result.error = message;
                     });

    controller.start();
    if (!controller.isRecording()) {
        if (result.error.isEmpty())
            result.error = QStringLiteral("la grabación no llegó a iniciarse");
        return result;
    }

    waitMs(milliseconds);
    controller.stop();

    result.complete = controller.lastFinishComplete();
    return result;
}

void verifyRecording(const QString &label, const Result &result,
                     int expectedMs, bool audioExpected, int toleranceMs)
{
    check(result.error.isEmpty(), label + QStringLiteral(": sin errores"),
          result.error);
    check(!result.path.isEmpty(), label + QStringLiteral(": archivo final"));
    check(result.complete, label + QStringLiteral(": cierre completo"),
          label);

    if (result.path.isEmpty())
        return;

    const Probe probe = probeFile(result.path);
    check(probe.hasVideo, label + QStringLiteral(": contiene vídeo"));
    check(probe.hasAudio == audioExpected, label + QStringLiteral(": audio esperado"),
          QStringLiteral("esperado=%1 obtenido=%2")
              .arg(audioExpected)
              .arg(probe.hasAudio));
    check(qAbs(probe.durationMs - expectedMs) < toleranceMs,
          label + QStringLiteral(": duración coherente"),
          QStringLiteral("esperado=%1 ms obtenido=%2 ms")
              .arg(expectedMs)
              .arg(probe.durationMs));

    if (probe.hasAudio != audioExpected) {
        const QString logPath = QFileInfo(result.path).path() + QLatin1Char('/')
            + QFileInfo(result.path).completeBaseName() + QStringLiteral(".log");

        QFile log(logPath);
        if (log.open(QIODevice::ReadOnly)) {
            const QString text = QString::fromUtf8(log.readAll());
            std::printf("---- registro %s ----\n%s\n", qPrintable(logPath),
                        qPrintable(text.right(2500)));
        }
    }
}

} // namespace

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);

    QTemporaryDir temp(QDir(QDir::tempPath()).filePath(QStringLiteral("vacta-e2e-XXXXXX")));
    if (!temp.isValid()) {
        std::printf("FAIL  no se pudo crear la carpeta temporal\n");
        return 2;
    }

    QDir().mkpath(temp.path());

    AppConfig &config = SettingsManager::instance().config();
    config.recording.directory = temp.path();
    config.recording.format = QStringLiteral("mp4");
    config.recording.codec = QStringLiteral("h264");
    config.recording.quality = QStringLiteral("alta");
    config.recording.resolution = QStringLiteral("640x360");
    config.recording.fps = 25;
    config.recording.fileNamePrefix = QStringLiteral("E2E");

    const QList<QAudioDevice> inputs = QMediaDevices::audioInputs();
    const bool audioExpected = !inputs.isEmpty();
    if (audioExpected) {
        config.audio.inputId = QString::fromUtf8(inputs.first().id());
        config.audio.inputName = inputs.first().description();
        config.audio.sampleRate = 48000;
        config.audio.channels = 2;
        std::printf("audio: %s\n", qPrintable(inputs.first().description()));
    } else {
        config.audio.inputId.clear();
        std::printf("audio: no hay entradas en este equipo\n");
    }
    SettingsManager::instance().save();

    CompositionView view;
    view.setCanvasSize(QSize(640, 360));
    view.addText(QStringLiteral("V-ACTA E2E"));

    std::printf("carpeta: %s\n", qPrintable(temp.path()));

    // ---------------------------------------------------------------------
    // 1. Grabacion normal de 12 s
    // ---------------------------------------------------------------------
    {
        RecordingController controller(&view);
        const Result result = record(controller, 12000);
        verifyRecording(QStringLiteral("normal"), result, 12000, audioExpected, 2500);
    }

    // ---------------------------------------------------------------------
    // 2. Pausa: 4 s + pausa 2 s + 4 s = 8 s de grabacion
    // ---------------------------------------------------------------------
    {
        RecordingController controller(&view);
        Result result;
        QObject::connect(&controller, &RecordingController::stopped,
                         [&result](const QString &path) { result.path = path; });
        QObject::connect(&controller, &RecordingController::errorOccurred,
                         [&result](const QString &message) {
                             if (result.error.isEmpty())
                                 result.error = message;
                         });

        controller.start();
        check(controller.isRecording(), QStringLiteral("pausa: la grabación inicia"));

        waitMs(4000);
        controller.togglePause();
        check(controller.isPaused(), QStringLiteral("pausa: el estado pasa a pausa"));
        waitMs(2000);
        controller.togglePause();
        check(!controller.isPaused(), QStringLiteral("pausa: se reanuda"));
        waitMs(4000);
        controller.stop();
        result.complete = controller.lastFinishComplete();

        verifyRecording(QStringLiteral("pausa"), result, 8000, audioExpected, 2500);
    }

    // ---------------------------------------------------------------------
    // 3. Caida del codificador durante la grabacion
    // ---------------------------------------------------------------------
    {
        RecordingController controller(&view);
        Result result;
        QObject::connect(&controller, &RecordingController::stopped,
                         [&result](const QString &path) { result.path = path; });
        QObject::connect(&controller, &RecordingController::errorOccurred,
                         [&result](const QString &message) {
                             if (result.error.isEmpty())
                                 result.error = message;
                         });

        controller.start();
        check(controller.isRecording(), QStringLiteral("caída: la grabación inicia"));

        waitMs(4000);

        QProcess::execute(QStringLiteral("taskkill"),
                          {QStringLiteral("/IM"), QStringLiteral("ffmpeg.exe"),
                           QStringLiteral("/F")});

        QElapsedTimer deadline;
        deadline.start();
        while (controller.isRecording() && deadline.elapsed() < 20000)
            waitMs(200);

        check(!controller.isRecording(),
              QStringLiteral("caída: el controlador se detiene solo"));
        check(!result.path.isEmpty(),
              QStringLiteral("caída: se entrega un archivo con lo grabado"));
        check(!controller.lastFinishComplete(),
              QStringLiteral("caída: la grabación se marca como incompleta"));

        if (!result.path.isEmpty()) {
            const Probe probe = probeFile(result.path);
            check(probe.hasVideo,
                  QStringLiteral("caída: el archivo conserva vídeo"));
            check(probe.durationMs > 1500,
                  QStringLiteral("caída: conserva los segundos grabados"),
                  QString::number(probe.durationMs));

            if (!probe.hasVideo) {
                const QFileInfo info(result.path);
                std::printf("archivo: %s (%lld bytes)\n", qPrintable(result.path),
                            static_cast<long long>(info.size()));

                const QString logPath = info.path() + QLatin1Char('/')
                    + info.completeBaseName() + QStringLiteral(".log");
                QFile log(logPath);
                if (log.open(QIODevice::ReadOnly)) {
                    std::printf("---- registro ----\n%s\n",
                                qPrintable(QString::fromUtf8(log.readAll())));
                }
            }
        }
    }

    // ---------------------------------------------------------------------
    // 4. Entrada de audio inexistente: no debe iniciarse una grabacion muda
    // ---------------------------------------------------------------------
    {
        AppConfig &cfg = SettingsManager::instance().config();
        const QString previousId = cfg.audio.inputId;
        const QString previousName = cfg.audio.inputName;

        cfg.audio.inputId =
            QStringLiteral("{0.0.1.00000000}.{00000000-0000-0000-0000-000000000000}");
        cfg.audio.inputName = QStringLiteral("Entrada inexistente");
        SettingsManager::instance().save();

        RecordingController controller(&view);
        bool errored = false;
        QObject::connect(&controller, &RecordingController::errorOccurred,
                         [&errored](const QString &) { errored = true; });

        controller.start();
        check(!controller.isRecording(),
              QStringLiteral("audio inválido: la grabación no se inicia"));
        check(errored, QStringLiteral("audio inválido: se informa del error"));

        cfg.audio.inputId = previousId;
        cfg.audio.inputName = previousName;
        SettingsManager::instance().save();
    }

    // ---------------------------------------------------------------------
    // 5. Volumen de entrada a cero: debe avisar y marcar la grabacion
    // ---------------------------------------------------------------------
    if (audioExpected) {
        AppConfig &cfg = SettingsManager::instance().config();
        const int previousVolume = cfg.audio.volume;
        cfg.audio.volume = 0;
        SettingsManager::instance().save();

        RecordingController controller(&view);
        Result result;
        bool warned = false;

        QObject::connect(&controller, &RecordingController::stopped,
                         [&result](const QString &path) { result.path = path; });
        QObject::connect(&controller, &RecordingController::warningOccurred,
                         [&warned](const QString &) { warned = true; });
        QObject::connect(&controller, &RecordingController::errorOccurred,
                         [&result](const QString &message) {
                             if (result.error.isEmpty())
                                 result.error = message;
                         });

        controller.start();
        waitMs(12000);
        controller.stop();

        check(!result.path.isEmpty(),
              QStringLiteral("silencio: se guarda el archivo"));
        check(!controller.lastFinishComplete(),
              QStringLiteral("silencio: la grabación se marca como incompleta"));
        check(warned, QStringLiteral("silencio: se avisa al usuario"));

        cfg.audio.volume = previousVolume;
        SettingsManager::instance().save();
    }

    std::printf("\nRESULTADO: %d correctas, %d fallidas\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}
