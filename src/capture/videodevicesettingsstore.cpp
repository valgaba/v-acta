#include "capture/videodevicesettingsstore.h"

VideoDeviceSettingsStore &VideoDeviceSettingsStore::instance()
{
    static VideoDeviceSettingsStore store;
    return store;
}

bool VideoDeviceSettingsStore::hasFormat(const QString &devicePath) const
{
    if (devicePath.isEmpty())
        return false;

    const AppConfig &config = SettingsManager::instance().config();
    const auto it = config.videoDevices.constFind(devicePath);
    return it != config.videoDevices.constEnd() && it.value().format.isValid();
}

VideoFormatConfig VideoDeviceSettingsStore::formatFor(const QString &devicePath) const
{
    if (devicePath.isEmpty())
        return VideoFormatConfig();

    const AppConfig &config = SettingsManager::instance().config();
    const auto it = config.videoDevices.constFind(devicePath);
    if (it == config.videoDevices.constEnd())
        return VideoFormatConfig();

    return it.value().format;
}

bool VideoDeviceSettingsStore::saveFormat(const QString &devicePath,
                                          const QString &name,
                                          const VideoFormatConfig &format,
                                          QString *error)
{
    if (devicePath.isEmpty() || !format.isValid()) {
        if (error)
            *error = QStringLiteral("Formato de dispositivo no válido.");
        return false;
    }

    AppConfig &config = SettingsManager::instance().config();
    VideoDeviceConfig &device = config.videoDevices[devicePath];
    device.devicePath = devicePath;
    device.name = name;
    device.format = format;

    return save(error);
}

bool VideoDeviceSettingsStore::save(QString *error)
{
    return SettingsManager::instance().save(error);
}
