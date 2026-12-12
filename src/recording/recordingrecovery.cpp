#include "recording/recordingrecovery.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStringList>

namespace {

const char *kFinalExtensions[] = {"mp4", "mov", "mkv", "avi"};

bool finalFileExists(const QDir &directory, const QString &baseName)
{
    for (const char *extension : kFinalExtensions) {
        if (QFileInfo::exists(
                directory.filePath(baseName + QLatin1Char('.')
                                   + QLatin1String(extension)))) {
            return true;
        }
    }

    return false;
}

} // namespace

QList<InterruptedRecording> RecordingRecovery::scan(const QString &directory)
{
    QList<InterruptedRecording> result;

    QDir dir(directory);
    if (!dir.exists())
        return result;

    const QRegularExpression videoPattern(
        QStringLiteral("^\\.(.+)_video\\.(mkv|mp4|mov|avi)$"));

    const QStringList entries =
        dir.entryList(QDir::Files | QDir::Hidden, QDir::Time);

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

    for (const QString &name : entries) {
        const QRegularExpressionMatch match = videoPattern.match(name);
        if (!match.hasMatch())
            continue;

        const QString baseName = match.captured(1);
        const QString videoPath = dir.filePath(name);
        const QFileInfo videoInfo(videoPath);

        if (!videoInfo.isFile() || videoInfo.size() <= 0)
            continue;

        if (finalFileExists(dir, baseName))
            continue;

        // Un temporal recien escrito pertenece a la grabacion en curso.
        if (nowMs - videoInfo.lastModified().toMSecsSinceEpoch() < 15000)
            continue;

        InterruptedRecording item;
        item.baseName = baseName;
        item.videoPath = videoPath;
        item.modifiedMs = videoInfo.lastModified().toMSecsSinceEpoch();

        const QString audioPath = dir.filePath(
            QStringLiteral(".%1_audio.wav").arg(baseName));
        if (QFileInfo::exists(audioPath))
            item.audioPath = audioPath;

        result.append(item);
    }

    return result;
}

bool RecordingRecovery::recover(const InterruptedRecording &item,
                                const QString &ffmpegPath,
                                const QString &format,
                                QString *outputPath,
                                QString *error)
{
    if (ffmpegPath.isEmpty()) {
        if (error)
            *error = QStringLiteral("No se encontro ffmpeg.exe.");
        return false;
    }

    const QFileInfo videoInfo(item.videoPath);
    if (!videoInfo.isFile() || videoInfo.size() <= 0) {
        if (error)
            *error = QStringLiteral("El video temporal ya no existe.");
        return false;
    }

    const QString requested = format.isEmpty() ? QStringLiteral("mkv") : format;

    const QString base = videoInfo.path() + QLatin1Char('/') + item.baseName;
    QString target = base + QLatin1Char('.') + requested;
    int suffix = 1;
    while (QFileInfo::exists(target)) {
        target = QStringLiteral("%1-%2.%3").arg(base).arg(suffix++).arg(requested);
    }

    const bool hasAudio = !item.audioPath.isEmpty()
        && QFileInfo::exists(item.audioPath);

    QStringList args;
    args << QStringLiteral("-hide_banner") << QStringLiteral("-loglevel")
         << QStringLiteral("error") << QStringLiteral("-nostdin")
         << QStringLiteral("-y")
         << QStringLiteral("-i") << item.videoPath;

    if (hasAudio) {
        args << QStringLiteral("-i") << item.audioPath
             << QStringLiteral("-map") << QStringLiteral("0:v:0")
             << QStringLiteral("-map") << QStringLiteral("1:a:0");
    }

    args << QStringLiteral("-c:v") << QStringLiteral("copy");

    if (hasAudio) {
        args << QStringLiteral("-c:a") << QStringLiteral("aac")
             << QStringLiteral("-b:a") << QStringLiteral("192k")
             << QStringLiteral("-shortest");
    }

    args << target;

    QProcess process;
    process.setProgram(ffmpegPath);
    process.setArguments(args);
    process.setProcessChannelMode(QProcess::SeparateChannels);
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();

    if (!process.waitForStarted(5000)) {
        if (error)
            *error = process.errorString();
        return false;
    }

    if (!process.waitForFinished(600000)) {
        process.kill();
        process.waitForFinished(3000);
        QFile::remove(target);
        if (error)
            *error = QStringLiteral("La recuperación no terminó a tiempo.");
        return false;
    }

    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (error) {
            const QString stderrText =
                QString::fromUtf8(process.readAllStandardError()).trimmed();
            *error = stderrText.isEmpty()
                ? QStringLiteral("FFmpeg no pudo unir los temporales.")
                : stderrText;
        }
        QFile::remove(target);
        return false;
    }

    const QFileInfo targetInfo(target);
    if (!targetInfo.isFile() || targetInfo.size() <= 0) {
        QFile::remove(target);
        if (error)
            *error = QStringLiteral("El archivo recuperado está vacío.");
        return false;
    }

    if (outputPath)
        *outputPath = target;

    return true;
}
