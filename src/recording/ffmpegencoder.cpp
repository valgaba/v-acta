#include "recording/ffmpegencoder.h"

#include <QProcess>
#include <QStringList>

namespace {

QString qualityCrf(const QString &quality)
{
    if (quality == QLatin1String("alta"))
        return QStringLiteral("18");
    if (quality == QLatin1String("baja"))
        return QStringLiteral("26");
    return QStringLiteral("22");
}

QString qualityMpeg4(const QString &quality)
{
    if (quality == QLatin1String("alta"))
        return QStringLiteral("3");
    if (quality == QLatin1String("baja"))
        return QStringLiteral("8");
    return QStringLiteral("5");
}

} // namespace

FfmpegEncoder::FfmpegEncoder(QObject *parent) : QObject(parent) {}

FfmpegEncoder::~FfmpegEncoder()
{
    abort();
}

bool FfmpegEncoder::start(const QString &ffmpegPath, const QString &outputPath,
                          const QSize &size, int fps, const QString &format,
                          const QString &codec, const QString &quality, QString *error)
{
    abort();

    if (ffmpegPath.isEmpty() || outputPath.isEmpty() || size.isEmpty()) {
        if (error)
            *error = tr("Configuración de grabación incompleta.");
        return false;
    }

    m_size = size;
    m_fps = qMax(1, fps);
    m_dropped = 0;
    m_backpressureWaits = 0;
    m_convertedFrame = QImage();
    m_convertedKey = 0;
    m_stderrLog.clear();

    m_process = new QProcess(this);
    m_process->setProgram(ffmpegPath);
    m_process->setArguments(buildArguments(outputPath, size, m_fps, format, codec, quality));
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(m_process, &QProcess::readyReadStandardError, this, [this]() {
        // Drenar stderr continuamente: un pipe lleno bloquearia a FFmpeg.
        if (!m_process)
            return;
        m_stderrLog += QString::fromUtf8(m_process->readAllStandardError());
        if (m_stderrLog.size() > 16384)
            m_stderrLog = m_stderrLog.right(16384);
    });

    m_process->start();
    if (!m_process->waitForStarted(5000)) {
        if (error)
            *error = tr("No se pudo iniciar FFmpeg: %1").arg(m_process->errorString());
        delete m_process;
        m_process = nullptr;
        return false;
    }

    return true;
}

bool FfmpegEncoder::writeFrame(const QImage &image)
{
    if (!m_process || m_process->state() != QProcess::Running)
        return false;

    // Cola acotada: si FFmpeg no puede consumir, no se permite que la memoria
    // del proceso crezca sin limite durante una sesion de varias horas.
    if (m_process->bytesToWrite() > 128 * 1024 * 1024) {
        ++m_backpressureWaits;
        m_process->waitForBytesWritten(200);
        if (m_process->bytesToWrite() > 128 * 1024 * 1024)
            return false;
    }

    QImage frame;
    if (m_convertedKey != image.cacheKey()
        || m_convertedFrame.size() != m_size
        || m_convertedFrame.isNull()) {
        frame = image;
        if (frame.size() != m_size)
            frame = frame.scaled(m_size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (frame.format() != QImage::Format_ARGB32)
            frame = frame.convertToFormat(QImage::Format_ARGB32);

        m_convertedFrame = frame;
        m_convertedKey = image.cacheKey();
    } else {
        frame = m_convertedFrame;
    }

    const int lineBytes = m_size.width() * 4;

    if (frame.bytesPerLine() == lineBytes) {
        return writeBuffer(reinterpret_cast<const char *>(frame.constBits()),
                           static_cast<qint64>(lineBytes) * m_size.height());
    }

    for (int row = 0; row < m_size.height(); ++row) {
        if (!writeBuffer(
                reinterpret_cast<const char *>(frame.constScanLine(row)),
                lineBytes)) {
            return false;
        }
    }

    return true;
}

bool FfmpegEncoder::writeBuffer(const char *data, qint64 size)
{
    qint64 writtenTotal = 0;
    while (writtenTotal < size) {
        const qint64 written = m_process->write(
            data + writtenTotal, size - writtenTotal);
        if (written <= 0)
            return false;
        writtenTotal += written;
    }
    return true;
}

bool FfmpegEncoder::finish(QString *error)
{
    if (!m_process)
        return true;

    m_process->closeWriteChannel();

    if (!m_process->waitForFinished(120000)) {
        if (error)
            *error = tr("FFmpeg no terminó a tiempo.");
        m_process->kill();
        m_process->waitForFinished(3000);
        delete m_process;
        m_process = nullptr;
        return false;
    }

    const bool ok = m_process->exitStatus() == QProcess::NormalExit
        && m_process->exitCode() == 0;

    if (!ok && error) {
        const QString stderrText =
            (m_stderrLog + QString::fromUtf8(m_process->readAllStandardError()))
                .trimmed();
        *error = stderrText.isEmpty()
            ? tr("FFmpeg terminó con un error.")
            : stderrText;
    }

    m_stderrLog.clear();
    delete m_process;
    m_process = nullptr;
    return ok;
}

void FfmpegEncoder::abort()
{
    if (!m_process)
        return;

    m_process->kill();
    m_process->waitForFinished(3000);
    delete m_process;
    m_process = nullptr;
}

bool FfmpegEncoder::isRunning() const
{
    return m_process && m_process->state() == QProcess::Running;
}

qint64 FfmpegEncoder::droppedFrames() const
{
    return m_dropped;
}

qint64 FfmpegEncoder::bytesToWrite() const
{
    return m_process ? m_process->bytesToWrite() : 0;
}

qint64 FfmpegEncoder::backpressureWaits() const
{
    return m_backpressureWaits;
}

QStringList FfmpegEncoder::buildArguments(const QString &outputPath, const QSize &size,
                                          int fps, const QString &format,
                                          const QString &codec, const QString &quality)
{
    QStringList args;
    args << QStringLiteral("-hide_banner") << QStringLiteral("-loglevel")
         << QStringLiteral("error") << QStringLiteral("-y")
         << QStringLiteral("-f") << QStringLiteral("rawvideo")
         << QStringLiteral("-pix_fmt") << QStringLiteral("bgra")
         << QStringLiteral("-s") << QStringLiteral("%1x%2").arg(size.width()).arg(size.height())
         << QStringLiteral("-r") << QString::number(fps)
         << QStringLiteral("-i") << QStringLiteral("pipe:0")
         << QStringLiteral("-an")
         << QStringLiteral("-flush_packets") << QStringLiteral("1");

    if (codec == QLatin1String("h265")) {
        args << QStringLiteral("-c:v") << QStringLiteral("libx265")
             << QStringLiteral("-preset") << QStringLiteral("fast")
             << QStringLiteral("-crf") << qualityCrf(quality)
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
        if (format == QLatin1String("mp4") || format == QLatin1String("mov"))
            args << QStringLiteral("-tag:v") << QStringLiteral("hvc1");
    } else if (codec == QLatin1String("mpeg4")) {
        args << QStringLiteral("-c:v") << QStringLiteral("mpeg4")
             << QStringLiteral("-q:v") << qualityMpeg4(quality);
    } else {
        args << QStringLiteral("-c:v") << QStringLiteral("libx264")
             << QStringLiteral("-preset") << QStringLiteral("veryfast")
             << QStringLiteral("-crf") << qualityCrf(quality)
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
    }

    // Sin +faststart: evita reescribir todo el archivo al cerrar una
    // grabacion de horas y reduce el riesgo de quedarse sin espacio o
    // abortar durante la segunda pasada. El MP4 queda con el indice al final,
    // que es valido para reproduccion local.
    args << outputPath;
    return args;
}
