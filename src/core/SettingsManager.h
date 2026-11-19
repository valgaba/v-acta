#ifndef SETTINGSMANAGER_H
#define SETTINGSMANAGER_H

#include <QMap>
#include <QString>

/* Configuracion persistente de V-ACTA (config.json junto al ejecutable).

   Agrupa lo que el usuario elige en Opciones y lo que comparten los paneles:
   audio de la grabacion, dispositivo de video y valores por defecto del
   codificador. La interfaz (geometria y divisores) se guarda aparte, en
   interface.ini, igual que en RADIT. */

struct AudioConfig
{
    QString inputId;          // Cadena vacia = sin audio
    QString inputName;
    int sampleRate = 48000;
    int channels = 2;
    int volume = 100;
    bool vuMeter = true;
    int offsetMs = 0;
};

struct VideoConfig
{
    QString deviceId;
    QString deviceName;
};

struct VideoFormatConfig
{
    int width = 0;
    int height = 0;
    double fps = 0.0;
    QString pixelFormat;

    bool isValid() const
    {
        return width > 0 && height > 0 && fps > 0.0;
    }
};

struct VideoDeviceConfig
{
    QString devicePath;
    QString name;
    VideoFormatConfig format;
};

struct RecordingConfig
{
    QString format = QStringLiteral("mp4");
    QString codec = QStringLiteral("h264");
    QString quality = QStringLiteral("alta");
    QString directory;
    QString fileNamePrefix = QStringLiteral("V-ACTA");
    int fps = 30;
    QString resolution = QStringLiteral("original");
};

struct AppConfig
{
    AudioConfig audio;
    VideoConfig video;
    RecordingConfig recording;
    QMap<QString, VideoDeviceConfig> videoDevices;
};
class SettingsManager
{
public:
    static SettingsManager &instance();

    const AppConfig &config() const;
    AppConfig &config();

    bool load(QString *error = nullptr);
    bool save(QString *error = nullptr);

    QString filePath() const;

private:
    SettingsManager();
    Q_DISABLE_COPY(SettingsManager)

    AppConfig m_config;
    QString m_filePath;
};

#endif // SETTINGSMANAGER_H
