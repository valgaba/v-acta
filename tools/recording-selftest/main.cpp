#include <QAudioDevice>
#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMediaDevices>
#include <QProcess>
#include <QRegularExpression>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>

#include "recording/audiorecorder.h"
#include "recording/ffmpegencoder.h"
#include "recording/recordingrecovery.h"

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
                    detail.isEmpty() ? "" : " -> ",
                    qPrintable(detail));
    }
    std::fflush(stdout);
}

struct Probe
{
    bool readable = false;
    qint64 durationMs = -1;
    bool hasVideo = false;
    bool hasAudio = false;
    QString text;
};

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

Probe probeFile(const QString &ffmpeg, const QString &path)
{
    Probe probe;

    QProcess process;
    process.setProgram(ffmpeg);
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

    probe.text = QString::fromUtf8(process.readAllStandardError());
    probe.durationMs = parseDurationMs(probe.text);
    probe.hasVideo = probe.text.contains(QLatin1String("Video:"));
    probe.hasAudio = probe.text.contains(QLatin1String("Audio:"));
    probe.readable = probe.durationMs > 0;
    return probe;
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

quint32 readUInt32(const QByteArray &data, int offset)
{
    if (offset + 4 > data.size())
        return 0;
    const auto *bytes = reinterpret_cast<const unsigned char *>(data.constData());
    return quint32(bytes[offset]) | (quint32(bytes[offset + 1]) << 8)
        | (quint32(bytes[offset + 2]) << 16) | (quint32(bytes[offset + 3]) << 24);
}

/* Simula una grabacion de video real: fotogramas generados por la aplicacion
   (sin camara) enviados por tuberia al codificador. */

void setOldModificationTime(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite))
        return;

    file.setFileTime(QDateTime::currentDateTime().addSecs(-300),
                     QFileDevice::FileModificationTime);
    file.close();
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    const QString ffmpeg = argc > 1
        ? QString::fromLocal8Bit(argv[1])
        : QDir(QCoreApplication::applicationDirPath())
              .filePath(QStringLiteral("ffmpeg.exe"));

    std::printf("ffmpeg: %s\n", qPrintable(ffmpeg));
    if (!QFileInfo::exists(ffmpeg)) {
        std::printf("FAIL  no se encuentra ffmpeg.exe\n");
        return 2;
    }

    QTemporaryDir temp;
    if (!temp.isValid()) {
        std::printf("FAIL  no se pudo crear la carpeta temporal\n");
        return 2;
    }

    // ---------------------------------------------------------------------
    // 1. Codificacion completa y cierre ordenado
    // ---------------------------------------------------------------------
    QString videoPath = temp.filePath(QStringLiteral("video.mkv"));
    {
        FfmpegEncoder encoder;
        QString error;
        bool ok = encoder.start(ffmpeg, videoPath, QSize(320, 240), 25,
                                QStringLiteral("h264"), QStringLiteral("alta"),
                                &error);
        check(ok, QStringLiteral("codificador inicia"), error);

        const int frames = 100; // 4 s a 25 fps
        for (int index = 0; ok && index < frames; ++index) {
            QImage frame(320, 240, QImage::Format_ARGB32);
            const int value = (index * 7) % 255;
            frame.fill(QColor::fromRgb(value, 40, 255 - value));
            ok = encoder.writeFrame(frame);
        }
        check(ok, QStringLiteral("100 fotogramas aceptados"));

        ok = encoder.finish(&error);
        check(ok, QStringLiteral("cierre del codificador"), error);

        const Probe probe = probeFile(ffmpeg, videoPath);
        check(probe.readable && probe.hasVideo,
              QStringLiteral("el MKV de trabajo es legible"),
              probe.text.left(200));
        check(qAbs(probe.durationMs - 4000) < 600,
              QStringLiteral("duración del video ~4 s"),
              QString::number(probe.durationMs));
    }

    // ---------------------------------------------------------------------
    // 2. Corte brusco del codificador (sin finish): el MKV debe sobrevivir
    // ---------------------------------------------------------------------
    {
        const QString crashPath = temp.filePath(QStringLiteral("crash.mkv"));
        FfmpegEncoder encoder;
        QString error;
        bool ok = encoder.start(ffmpeg, crashPath, QSize(320, 240), 25,
                                QStringLiteral("h264"), QStringLiteral("alta"),
                                &error);
        check(ok, QStringLiteral("segundo codificador inicia"), error);

        for (int index = 0; ok && index < 250; ++index) {
            QImage frame(320, 240, QImage::Format_ARGB32);
            frame.fill(QColor::fromRgb((index * 3) % 255, 90, 20));
            encoder.writeFrame(frame);
        }

        // Una caida real ocurre con la grabacion ya en marcha: se deja que
        // FFmpeg consuma la cola y escriba los primeros paquetes.
        waitMs(1500);

        const qint64 sizeBeforeCrash = QFileInfo(crashPath).size();
        encoder.abort(); // como una caida de la aplicacion

        check(sizeBeforeCrash > 0,
              QStringLiteral("el MKV crece antes del corte"),
              QString::number(sizeBeforeCrash));

        const Probe rawProbe = probeFile(ffmpeg, crashPath);
        check(rawProbe.hasVideo,
              QStringLiteral("el MKV cortado conserva la pista de video"),
              rawProbe.text.left(200));

        // Un MKV sin cerrar no declara duracion, pero debe poder remuxearse.
        InterruptedRecording crashItem;
        crashItem.baseName = QStringLiteral("crash");
        crashItem.videoPath = crashPath;

        QString crashOutput;
        QString crashError;
        const bool crashRecovered = RecordingRecovery::recover(
            crashItem, ffmpeg, QStringLiteral("mkv"), &crashOutput, &crashError);
        check(crashRecovered, QStringLiteral("el MKV cortado se puede remuxear"),
              crashError);

        if (crashRecovered) {
            const Probe recoveredProbe = probeFile(ffmpeg, crashOutput);
            check(recoveredProbe.durationMs > 1000,
                  QStringLiteral("el MKV cortado conserva segundos de vídeo"),
                  QString::number(recoveredProbe.durationMs));
        }
    }

    // ---------------------------------------------------------------------
    // 3. Audio real del sistema, con copia a mitad de grabacion
    // ---------------------------------------------------------------------
    QString audioPath = temp.filePath(QStringLiteral("audio.wav"));
    QString crashedAudioPath = temp.filePath(QStringLiteral("audio_crash.wav"));
    bool audioRecorded = false;

    const QList<QAudioDevice> inputs = QMediaDevices::audioInputs();
    if (inputs.isEmpty()) {
        std::printf("SKIP  no hay entradas de audio en este equipo\n");
    } else {
        AudioRecorder recorder;
        QString error;
        const QAudioDevice device = inputs.first();

        const bool started = recorder.startMonitor(QString::fromUtf8(device.id()),
                                                    44100, 2, 100, &error);
        check(started, QStringLiteral("monitor de audio inicia"), error);

        if (started) {
            const bool recording =
                recorder.startRecording(audioPath, &error);
            check(recording, QStringLiteral("grabacion de audio inicia"), error);

            if (recording) {
                // A los 2,5 s se copia el WAV como si la aplicacion hubiera
                // muerto en ese instante.
                QTimer::singleShot(2500, [&]() {
                    QFile::copy(audioPath, crashedAudioPath);
                });

                waitMs(4000);

                recorder.stopRecording();
                recorder.stopMonitor();

                const QFileInfo wavInfo(audioPath);
                const qint64 expected = 4LL * 44100 * 2 * 2;
                check(qAbs(wavInfo.size() - expected) < 44100 * 2 * 2,
                      QStringLiteral("WAV con ~4 s de audio"),
                      QString::number(wavInfo.size()));

                QFile file(audioPath);
                if (file.open(QIODevice::ReadOnly)) {
                    const QByteArray header = file.read(44);
                    const quint32 riff = readUInt32(header, 4);
                    const quint32 data = readUInt32(header, 40);
                    check(data > 0 && riff == data + 36,
                          QStringLiteral("cabecera WAV coherente"),
                          QStringLiteral("riff=%1 data=%2").arg(riff).arg(data));

                    // Nivel real capturado: sirve para distinguir "no llega
                    // audio" de "llega silencio".
                    const QByteArray pcm = file.readAll();
                    const auto *samples =
                        reinterpret_cast<const qint16 *>(pcm.constData());
                    const int count = pcm.size() / 2;
                    int peak = 0;
                    for (int index = 0; index < count; ++index)
                        peak = qMax(peak, qAbs(static_cast<int>(samples[index])));

                    const double dbfs = peak > 0
                        ? 20.0 * std::log10(peak / 32768.0)
                        : -120.0;
                    std::printf("nivel de audio capturado: pico %.1f dBFS\n", dbfs);
                    check(peak > 0, QStringLiteral("el WAV contiene muestras"));
                }

                const Probe wavProbe = probeFile(ffmpeg, audioPath);
                check(wavProbe.hasAudio, QStringLiteral("WAV legible por FFmpeg"));

                const Probe crashProbe = probeFile(ffmpeg, crashedAudioPath);
                check(crashProbe.hasAudio && crashProbe.durationMs > 1500,
                      QStringLiteral("copia del WAV a mitad de grabacion es valida"),
                      QString::number(crashProbe.durationMs));

                audioRecorded = true;
            }
        }
    }

    // ---------------------------------------------------------------------
    // 4. Recuperacion de una grabacion interrumpida
    // ---------------------------------------------------------------------
    {
        const QString recoveryDir = temp.filePath(QStringLiteral("recuperacion"));
        QDir().mkpath(recoveryDir);

        const QString base = QStringLiteral("V-ACTA_2026-01-01_10-00-00");
        const QString tempVideo = recoveryDir + '/' + '.' + base + QStringLiteral("_video.mkv");
        const QString tempAudio = recoveryDir + '/' + '.' + base + QStringLiteral("_audio.wav");

        QFile::copy(videoPath, tempVideo);

        bool withAudio = false;
        if (audioRecorded)
            withAudio = QFile::copy(audioPath, tempAudio);

        // Los temporales deben parecer antiguos para que el escaneo los trate
        // como una sesion interrumpida.
        setOldModificationTime(tempVideo);
        if (withAudio)
            setOldModificationTime(tempAudio);

        const QList<InterruptedRecording> items = RecordingRecovery::scan(recoveryDir);
        check(items.size() == 1, QStringLiteral("se detecta la grabacion interrumpida"),
              QString::number(items.size()));

        if (items.size() == 1) {
            QString output;
            QString error;
            const bool recovered = RecordingRecovery::recover(
                items.first(), ffmpeg, QStringLiteral("mp4"), &output, &error);
            check(recovered, QStringLiteral("recuperacion sin recodificar"), error);

            if (recovered) {
                const Probe probe = probeFile(ffmpeg, output);
                check(probe.hasVideo, QStringLiteral("archivo recuperado con video"));
                check(withAudio == probe.hasAudio,
                      QStringLiteral("archivo recuperado con audio"),
                      QStringLiteral("esperado=%1 obtenido=%2")
                          .arg(withAudio)
                          .arg(probe.hasAudio));
            }
        }
    }

    std::printf("\nRESULTADO: %d correctas, %d fallidas\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}
