#include "capture/videodevicepropertiesservice.h"

#include <QCameraDevice>
#include <QList>
#include <QMediaDevices>
#include <QSet>

#include <algorithm>
#include <limits>

namespace {

bool formatLessThan(const VideoFormatInfo &left, const VideoFormatInfo &right)
{
    const qint64 leftArea = static_cast<qint64>(left.resolution.width())
        * left.resolution.height();
    const qint64 rightArea = static_cast<qint64>(right.resolution.width())
        * right.resolution.height();

    if (leftArea != rightArea)
        return leftArea > rightArea;

    if (left.pixelFormatName != right.pixelFormatName)
        return left.pixelFormatName < right.pixelFormatName;

    return left.maxFrameRate > right.maxFrameRate;
}

} // namespace

QList<VideoDeviceInfo> VideoDevicePropertiesService::devices()
{
    QList<VideoDeviceInfo> result;

    const QList<QCameraDevice> cameras = QMediaDevices::videoInputs();
    for (const QCameraDevice &camera : cameras) {
        const QString id = QString::fromUtf8(camera.id());
        if (id.isEmpty())
            continue;

        VideoDeviceInfo info;
        info.devicePath = id;
        info.qtId = id;
        info.name = camera.description();
        info.description = camera.description();
        info.isDefault = camera.isDefault();
        result.append(info);
    }

    return result;
}

VideoDeviceInfo VideoDevicePropertiesService::device(const QString &devicePath)
{
    const QList<VideoDeviceInfo> all = devices();
    for (const VideoDeviceInfo &info : all) {
        if (info.devicePath == devicePath)
            return info;
    }
    return VideoDeviceInfo();
}

QList<VideoFormatInfo> VideoDevicePropertiesService::formats(const QString &devicePath)
{
    QList<VideoFormatInfo> result;

    const QList<QCameraDevice> cameras = QMediaDevices::videoInputs();
    for (const QCameraDevice &camera : cameras) {
        if (QString::fromUtf8(camera.id()) != devicePath)
            continue;

        QSet<QString> seen;
        const QList<QCameraFormat> formats = camera.videoFormats();
        for (const QCameraFormat &cameraFormat : formats) {
            if (cameraFormat.isNull() || cameraFormat.resolution().isEmpty())
                continue;

            VideoFormatInfo info;
            info.cameraFormat = cameraFormat;
            info.resolution = cameraFormat.resolution();
            info.minFrameRate = cameraFormat.minFrameRate();
            info.maxFrameRate = cameraFormat.maxFrameRate();
            info.pixelFormat = cameraFormat.pixelFormat();
            info.pixelFormatName = pixelFormatName(info.pixelFormat);

            if (!seen.contains(info.key())) {
                seen.insert(info.key());
                result.append(info);
            }
        }
        break;
    }

    std::sort(result.begin(), result.end(), formatLessThan);
    return result;
}

VideoFormatInfo VideoDevicePropertiesService::formatFromConfig(
    const QString &devicePath, const VideoFormatConfig &config)
{
    if (!config.isValid())
        return VideoFormatInfo();

    const QList<VideoFormatInfo> available = formats(devicePath);

    auto resolutionMatches = [&config](const VideoFormatInfo &info) {
        return info.resolution.width() == config.width
            && info.resolution.height() == config.height;
    };

    auto pixelMatches = [&config](const VideoFormatInfo &info) {
        return config.pixelFormat.isEmpty()
            || info.pixelFormatName.compare(config.pixelFormat, Qt::CaseInsensitive) == 0;
    };

    // 1. Coincidencia exacta de resolucion, pixel format y FPS dentro del rango.
    for (const VideoFormatInfo &info : available) {
        if (!resolutionMatches(info) || !pixelMatches(info))
            continue;

        if (config.fps >= info.minFrameRate - 0.01
            && config.fps <= info.maxFrameRate + 0.01) {
            return info;
        }
    }

    // 2. Misma resolucion y pixel format; se elige el rango mas cercano.
    VideoFormatInfo closest;
    float closestDistance = std::numeric_limits<float>::max();
    for (const VideoFormatInfo &info : available) {
        if (!resolutionMatches(info) || !pixelMatches(info))
            continue;

        const float distance = qAbs(info.maxFrameRate - static_cast<float>(config.fps));
        if (distance < closestDistance) {
            closestDistance = distance;
            closest = info;
        }
    }
    if (closest.isValid())
        return closest;

    // 3. Misma resolucion, cualquier pixel format.
    for (const VideoFormatInfo &info : available) {
        if (resolutionMatches(info))
            return info;
    }

    return VideoFormatInfo();
}

VideoFormatInfo VideoDevicePropertiesService::defaultFormat(const QString &devicePath)
{
    const QList<VideoFormatInfo> available = formats(devicePath);
    if (available.isEmpty())
        return VideoFormatInfo();

    // Preferencia de referencia de V-ACTA: 1920x1080, 16:9 y 25 fps.
    VideoFormatInfo best;
    int bestScore = std::numeric_limits<int>::max();

    for (const VideoFormatInfo &info : available) {
        int score = qAbs(info.resolution.width() - 1920)
            + qAbs(info.resolution.height() - 1080);

        if (info.resolution.width() * 9 == info.resolution.height() * 16)
            score -= 150;
        if (info.maxFrameRate < 24.0f)
            score += 500;
        score += qAbs(qRound(info.maxFrameRate) - 25) * 20;

        if (score < bestScore) {
            bestScore = score;
            best = info;
        }
    }

    return best.isValid() ? best : available.first();
}

VideoFormatConfig VideoDevicePropertiesService::configFromFormat(
    const VideoFormatInfo &format)
{
    VideoFormatConfig config;
    if (!format.isValid())
        return config;

    config.width = format.resolution.width();
    config.height = format.resolution.height();
    config.fps = format.maxFrameRate;
    config.pixelFormat = format.pixelFormatName;
    return config;
}

QCameraFormat VideoDevicePropertiesService::cameraFormatFor(
    const QString &devicePath, const VideoFormatInfo &format)
{
    if (!format.isValid())
        return QCameraFormat();

    const QList<VideoFormatInfo> available = formats(devicePath);

    QCameraFormat resolutionMatch;
    for (const VideoFormatInfo &candidate : available) {
        if (candidate.resolution != format.resolution)
            continue;

        if (resolutionMatch.isNull())
            resolutionMatch = candidate.cameraFormat;

        if (!format.pixelFormatName.isEmpty()
            && candidate.pixelFormatName != format.pixelFormatName) {
            continue;
        }

        if (qAbs(candidate.maxFrameRate - format.maxFrameRate) < 0.6f)
            return candidate.cameraFormat;
    }

    if (!resolutionMatch.isNull())
        return resolutionMatch;

    return QCameraFormat();
}

QString VideoDevicePropertiesService::pixelFormatName(
    QVideoFrameFormat::PixelFormat format)
{
    switch (format) {
    case QVideoFrameFormat::Format_Jpeg:
        return QStringLiteral("MJPEG");
    case QVideoFrameFormat::Format_YUYV:
        return QStringLiteral("YUY2");
    case QVideoFrameFormat::Format_UYVY:
        return QStringLiteral("UYVY");
    case QVideoFrameFormat::Format_NV12:
        return QStringLiteral("NV12");
    case QVideoFrameFormat::Format_NV21:
        return QStringLiteral("NV21");
    case QVideoFrameFormat::Format_YV12:
        return QStringLiteral("YV12");
    case QVideoFrameFormat::Format_YUV420P:
        return QStringLiteral("I420");
    case QVideoFrameFormat::Format_ARGB8888:
        return QStringLiteral("ARGB32");
    case QVideoFrameFormat::Format_XRGB8888:
        return QStringLiteral("RGB32");
    case QVideoFrameFormat::Format_BGRA8888:
        return QStringLiteral("BGRA32");
    case QVideoFrameFormat::Format_RGBX8888:
        return QStringLiteral("RGBX32");
    case QVideoFrameFormat::Format_AYUV:
        return QStringLiteral("AYUV");
    case QVideoFrameFormat::Format_P010:
        return QStringLiteral("P010");
    default:
        break;
    }

    return QStringLiteral("Formato %1").arg(static_cast<int>(format));
}

QString VideoDevicePropertiesService::resolutionText(const QSize &resolution)
{
    return QStringLiteral("%1 × %2")
        .arg(resolution.width())
        .arg(resolution.height());
}
