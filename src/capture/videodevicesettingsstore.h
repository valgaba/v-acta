#ifndef VIDEODEVICESETTINGSSTORE_H
#define VIDEODEVICESETTINGSSTORE_H

#include "core/SettingsManager.h"

#include <QString>

/* Persistencia de la configuracion de cada camara.

   La clave es la ruta estable del dispositivo (DevicePath), nunca el indice de
   la lista ni el nombre visible. */

class VideoDeviceSettingsStore
{
public:
    static VideoDeviceSettingsStore &instance();

    bool hasFormat(const QString &devicePath) const;
    VideoFormatConfig formatFor(const QString &devicePath) const;

    bool saveFormat(const QString &devicePath, const QString &name,
                    const VideoFormatConfig &format, QString *error = nullptr);
    bool save(QString *error = nullptr);

private:
    VideoDeviceSettingsStore() = default;
};

#endif // VIDEODEVICESETTINGSSTORE_H
