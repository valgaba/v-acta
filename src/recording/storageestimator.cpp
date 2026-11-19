#include "recording/storageestimator.h"

#include "capture/videoconfigurationservice.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStorageInfo>

#include <algorithm>

namespace {

constexpr qint64 kReserveBytes = 256LL * 1024 * 1024;
constexpr qint64 kCriticalFreeBytes = 512LL * 1024 * 1024;
constexpr qint64 kWarningFreeBytes = 5LL * 1024 * 1024 * 1024;
constexpr qint64 kCriticalSeconds = 10 * 60;
constexpr qint64 kWarningSeconds = 3 * 60 * 60;

QString existingDirectory(const QString &directory)
{
    QString path = directory.trimmed();
    if (path.isEmpty())
        path = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (path.isEmpty())
        path = QDir::homePath();

    QFileInfo info(path);
    if (info.exists() && info.isDir())
        return info.absoluteFilePath();

    QDir parent(path);
    while (!parent.exists()) {
        if (!parent.cdUp())
            break;
    }
    return parent.exists() ? parent.absolutePath() : QString();
}

QString stateMessage(StorageState state, const QString &error)
{
    switch (state) {
    case StorageState::Normal:
        return QStringLiteral("Espacio suficiente para una sesión larga.");
    case StorageState::Warning:
        return QStringLiteral(
            "Espacio limitado para una sesión de 3 horas. Revisa el destino.");
    case StorageState::Critical:
        return QStringLiteral(
            "Espacio crítico: queda menos de 10 minutos o menos de 512 MB.");
    case StorageState::Error:
        return error.isEmpty() ? QStringLiteral("No se puede consultar el disco.")
                               : error;
    default:
        return QStringLiteral("Calculando almacenamiento…");
    }
}

} // namespace

double StorageEstimator::estimatedBytesPerSecond(
    const RecordingConfig &recording, const VideoFormatInfo &input,
    const QSize &canvasSize)
{
    const VideoOutputPlan plan = VideoConfigurationService::plan(
        input, recording, canvasSize);

    const double width = plan.resolution.width();
    const double height = plan.resolution.height();
    const double fps = plan.fps > 0 ? plan.fps : 25.0;
    const double pixelFactor =
        (width * height) / (1920.0 * 1080.0) * (fps / 25.0);

    double qualityFactor = 1.0;
    if (recording.quality == QLatin1String("alta"))
        qualityFactor = 1.6;
    else if (recording.quality == QLatin1String("baja"))
        qualityFactor = 0.65;

    double codecFactor = 1.0;
    if (recording.codec == QLatin1String("h265"))
        codecFactor = 0.70;
    else if (recording.codec == QLatin1String("mpeg4"))
        codecFactor = 1.20;

    // 4 Mbps de referencia para 1080p25 en calidad media. El 15 % adicional
    // y el 3 % de contenedor son un margen conservador para CRF variable.
    const double videoMbps =
        4.0 * pixelFactor * qualityFactor * codecFactor * 1.15;
    const double audioMbps = 0.192;
    const double totalMbps = (videoMbps + audioMbps) * 1.03;

    return totalMbps * 1000000.0 / 8.0;
}

StorageInfo StorageEstimator::estimate(const QString &directory,
                                       const RecordingConfig &recording,
                                       const VideoFormatInfo &input,
                                       const QSize &canvasSize,
                                       qint64 measuredBytes,
                                       qint64 measuredElapsedMs)
{
    StorageInfo info;
    info.path = directory;

    const QString existing = existingDirectory(directory);
    if (existing.isEmpty()) {
        info.state = StorageState::Error;
        info.message = QStringLiteral(
            "La carpeta de destino no existe y no se puede consultar el volumen.");
        return info;
    }

    const QStorageInfo storage(existing);
    if (!storage.isValid() || !storage.isReady()) {
        info.state = StorageState::Error;
        info.message = QStringLiteral(
            "No se puede consultar el espacio libre del volumen de destino.");
        return info;
    }

    const qint64 total = storage.bytesTotal();
    const qint64 available = storage.bytesAvailable();
    const qint64 free = storage.bytesFree();
    if (total <= 0 || available < 0 || free < 0) {
        info.state = StorageState::Error;
        info.message = QStringLiteral(
            "El volumen de destino no devolvió cifras de capacidad válidas.");
        return info;
    }

    info.valid = true;
    info.totalBytes = static_cast<quint64>(total);
    info.freeBytes = static_cast<quint64>(available);
    info.usedBytes = static_cast<quint64>(qMax<qint64>(0, total - free));
    info.volume = QDir::toNativeSeparators(storage.rootPath());
    while (info.volume.endsWith(QLatin1Char('\\'))
           || info.volume.endsWith(QLatin1Char('/'))) {
        info.volume.chop(1);
    }
    const QString displayName = storage.displayName().trimmed();
    if (!displayName.isEmpty() && displayName != storage.rootPath()
        && !info.volume.isEmpty()) {
        info.volume = QStringLiteral("%1 (%2)").arg(displayName, info.volume);
    }

    if (measuredBytes > 0 && measuredElapsedMs >= 5000) {
        info.bytesPerSecond =
            (static_cast<double>(measuredBytes) * 1000.0
             / static_cast<double>(measuredElapsedMs))
            * 1.03;
        info.measured = true;
        info.approximate = true;
    } else {
        info.bytesPerSecond = estimatedBytesPerSecond(
            recording, input, canvasSize);
        info.approximate = true;
    }

    const qint64 usable = qMax<qint64>(0, available - kReserveBytes);

    if (info.bytesPerSecond <= 0.0) {
        info.state = StorageState::Error;
        info.message = QStringLiteral(
            "No se pudo estimar la tasa de escritura de la grabación.");
        return info;
    }

    info.secondsRemaining = static_cast<qint64>(
        static_cast<double>(usable) / info.bytesPerSecond);

    if (available < kCriticalFreeBytes
        || info.secondsRemaining < kCriticalSeconds) {
        info.state = StorageState::Critical;
    } else if (available < kWarningFreeBytes
               || info.secondsRemaining < kWarningSeconds) {
        info.state = StorageState::Warning;
    } else {
        info.state = StorageState::Normal;
    }

    info.message = stateMessage(info.state, QString());
    if (info.measured) {
        info.message += QStringLiteral(
            " Tasa calculada con el crecimiento real de esta grabación.");
    } else {
        info.message += QStringLiteral(
            " Estimación aproximada para CRF; el contenido y el movimiento "
            "pueden cambiar el tamaño final.");
    }

    return info;
}
