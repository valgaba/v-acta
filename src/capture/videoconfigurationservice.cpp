#include "capture/videoconfigurationservice.h"

#include <QStringList>

#include <limits>

namespace {

QSize normalized(QSize size)
{
    if (!size.isValid() || size.isEmpty())
        return QSize();
    size.setWidth(qMax(16, size.width() & ~1));
    size.setHeight(qMax(16, size.height() & ~1));
    return size;
}

} // namespace

VideoFormatInfo VideoConfigurationService::recommendedInput(
    const QList<VideoFormatInfo> &available)
{
    VideoFormatInfo best;
    int bestScore = std::numeric_limits<int>::max();

    for (const VideoFormatInfo &format : available) {
        if (!format.isValid())
            continue;

        const int width = format.resolution.width();
        const int height = format.resolution.height();
        int score = qAbs(width - 1920) + qAbs(height - 1080);

        // V-ACTA prefiere 1080p; 720p solo si la camara no ofrece 1080p.
        if (width == 1920 && height == 1080)
            score -= 1000;
        else if (width == 1280 && height == 720)
            score -= 500;

        // Para video-actas se prefiere 25 fps, pero no se descarta una camara
        // que solo ofrezca otro valor.
        score += qAbs(qRound(format.maxFrameRate) - 25) * 20;
        if (format.maxFrameRate < 24.0f)
            score += 2000;

        if (score < bestScore) {
            bestScore = score;
            best = format;
        }
    }

    return best;
}

VideoOutputPlan VideoConfigurationService::plan(
    const VideoFormatInfo &input,
    const RecordingConfig &recording,
    const QSize &canvasSize)
{
    VideoOutputPlan plan;

    const QSize canvas = normalized(canvasSize);
    const QSize inputSize = input.resolution.isValid()
        ? normalized(input.resolution)
        : QSize();
    const int inputFps = input.maxFrameRate > 0.0f
        ? qBound(1, qRound(input.maxFrameRate), 60)
        : 30;

    QSize outputSize;
    if (recording.resolution == QLatin1String("input")) {
        outputSize = inputSize.isValid() ? inputSize : canvas;
    } else if (recording.resolution == QLatin1String("original")) {
        outputSize = canvas;
    } else {
        const QStringList parts = recording.resolution.split(QLatin1Char('x'));
        if (parts.size() == 2)
            outputSize = QSize(parts.at(0).toInt(), parts.at(1).toInt());
    }

    plan.resolution = outputSize.isValid() ? normalized(outputSize) : canvas;
    plan.fps = recording.fps > 0
        ? qBound(1, recording.fps, 60)
        : inputFps;
    plan.valid = plan.resolution.isValid() && plan.fps > 0;

    if (inputSize.isValid() && plan.resolution.isValid()) {
        plan.resolutionConverted = inputSize != plan.resolution;
        plan.upscale = static_cast<qint64>(plan.resolution.width())
                * plan.resolution.height()
            > static_cast<qint64>(inputSize.width()) * inputSize.height();
        plan.frameRateConverted = qAbs(plan.fps - inputFps) >= 1;
        plan.matches = !plan.resolutionConverted && !plan.frameRateConverted;
    }

    plan.entryText = QStringLiteral("Entrada de cámara: %1 × %2 — %3 FPS")
                         .arg(inputSize.isValid() ? inputSize.width() : 0)
                         .arg(inputSize.isValid() ? inputSize.height() : 0)
                         .arg(inputFps);
    plan.outputText = QStringLiteral("Salida de grabación: %1 × %2 — %3 FPS")
                          .arg(plan.resolution.width())
                          .arg(plan.resolution.height())
                          .arg(plan.fps);

    QStringList warnings;
    if (plan.upscale) {
        warnings << QStringLiteral(
            "La salida es mayor que la entrada: se ampliará la imagen y no se "
            "creará detalle real.");
    } else if (plan.resolutionConverted) {
        warnings << QStringLiteral(
            "La salida tiene otra resolución: se escalará la imagen.");
    }

    if (plan.frameRateConverted) {
        warnings << QStringLiteral(
            "La salida tiene otra frecuencia: se adaptarán los fotogramas y "
            "puede aumentar el uso de CPU.");
    }

    if (plan.matches) {
        plan.statusText = QStringLiteral(
            "Configuración coincidente, sin conversión de resolución ni de FPS.");
    } else if (warnings.isEmpty()) {
        plan.statusText = QStringLiteral(
            "La entrada y la salida no coinciden; revisa la configuración.");
    } else {
        plan.statusText = QStringLiteral(
            "Hay conversiones entre la cámara y la grabación.");
    }

    plan.warningText = warnings.join(QLatin1Char(' '));
    return plan;
}

VideoFormatInfo VideoConfigurationService::savedInputFormat(
    const QString &devicePath)
{
    const AppConfig &config = SettingsManager::instance().config();
    const VideoFormatConfig saved =
        config.videoDevices.value(devicePath).format;

    VideoFormatInfo format;
    if (!saved.isValid())
        return format;

    format.resolution = QSize(saved.width, saved.height);
    format.minFrameRate = static_cast<float>(saved.fps);
    format.maxFrameRate = static_cast<float>(saved.fps);
    format.pixelFormatName = saved.pixelFormat;
    return format;
}

QString VideoConfigurationService::qualityDescription(const QString &codec,
                                                       const QString &quality)
{
    const QString level = quality == QLatin1String("alta")
        ? QStringLiteral("alta")
        : (quality == QLatin1String("baja") ? QStringLiteral("baja")
                                            : QStringLiteral("media"));

    if (codec == QLatin1String("mpeg4")) {
        const int q = quality == QLatin1String("alta")
            ? 3
            : (quality == QLatin1String("baja") ? 8 : 5);
        return QStringLiteral(
            "MPEG-4: q:v %1 (%2). Un valor menor produce más calidad y un "
            "archivo mayor.")
            .arg(q)
            .arg(level);
    }

    const int crf = quality == QLatin1String("alta")
        ? 18
        : (quality == QLatin1String("baja") ? 26 : 22);
    return QStringLiteral(
        "%1: CRF %2 (%3). Un CRF menor produce más calidad y un archivo "
        "mayor; no cambia la resolución ni los FPS.")
        .arg(codec == QLatin1String("h265") ? QStringLiteral("H.265")
                                            : QStringLiteral("H.264"))
        .arg(crf)
        .arg(level);
}

QString VideoConfigurationService::fpsText(int fps)
{
    return fps > 0 ? QStringLiteral("%1 FPS").arg(fps)
                   : QStringLiteral("Igual que la entrada");
}
