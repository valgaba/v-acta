#include "core/SettingsManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

SettingsManager &SettingsManager::instance()
{
    static SettingsManager manager;
    return manager;
}

SettingsManager::SettingsManager()
{
    m_filePath = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("config.json"));

    QString movies = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (movies.isEmpty())
        movies = QDir::homePath();
    m_config.recording.directory = QDir(movies).filePath(QStringLiteral("V-ACTA"));
}

const AppConfig &SettingsManager::config() const
{
    return m_config;
}

AppConfig &SettingsManager::config()
{
    return m_config;
}

QString SettingsManager::filePath() const
{
    return m_filePath;
}

bool SettingsManager::load(QString *error)
{
    QFile file(m_filePath);
    if (!file.exists())
        return true;

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error)
            *error = parseError.errorString();
        return false;
    }

    const QJsonObject root = document.object();

    const QJsonObject audio = root.value(QStringLiteral("audio")).toObject();
    m_config.audio.inputId = audio.value(QStringLiteral("inputId")).toString();
    m_config.audio.inputName = audio.value(QStringLiteral("inputName")).toString();
    m_config.audio.sampleRate = audio.value(QStringLiteral("sampleRate")).toInt(48000);
    m_config.audio.channels = audio.value(QStringLiteral("channels")).toInt(2);
    m_config.audio.volume = audio.value(QStringLiteral("volume")).toInt(100);
    m_config.audio.vuMeter = audio.value(QStringLiteral("vuMeter")).toBool(true);
    m_config.audio.offsetMs = audio.value(QStringLiteral("offsetMs")).toInt(0);

    const QJsonObject video = root.value(QStringLiteral("video")).toObject();
    m_config.video.deviceId = video.value(QStringLiteral("deviceId")).toString();
    m_config.video.deviceName = video.value(QStringLiteral("deviceName")).toString();

    m_config.videoDevices.clear();
    const QJsonObject videoDevices = root.value(QStringLiteral("videoDevices")).toObject();
    for (auto it = videoDevices.constBegin(); it != videoDevices.constEnd(); ++it) {
        const QJsonObject object = it.value().toObject();
        VideoDeviceConfig device;
        device.devicePath = object.value(QStringLiteral("devicePath")).toString(it.key());
        device.name = object.value(QStringLiteral("name")).toString();
        const QJsonObject format = object.value(QStringLiteral("format")).toObject();
        device.format.width = format.value(QStringLiteral("width")).toInt();
        device.format.height = format.value(QStringLiteral("height")).toInt();
        device.format.fps = format.value(QStringLiteral("fps")).toDouble();
        device.format.pixelFormat = format.value(QStringLiteral("pixelFormat")).toString();
        m_config.videoDevices.insert(it.key(), device);
    }

    const QJsonObject recording = root.value(QStringLiteral("recording")).toObject();
    m_config.recording.format = recording.value(QStringLiteral("format")).toString(m_config.recording.format);
    m_config.recording.codec = recording.value(QStringLiteral("codec")).toString(m_config.recording.codec);
    m_config.recording.quality = recording.value(QStringLiteral("quality")).toString(m_config.recording.quality);
    m_config.recording.directory = recording.value(QStringLiteral("directory"))
                                       .toString(m_config.recording.directory);
    m_config.recording.fileNamePrefix = recording.value(QStringLiteral("fileNamePrefix"))
                                            .toString(m_config.recording.fileNamePrefix);
    m_config.recording.fps = recording.value(QStringLiteral("fps")).toInt(m_config.recording.fps);
    m_config.recording.resolution = recording.value(QStringLiteral("resolution"))
                                        .toString(m_config.recording.resolution);

    if (m_config.recording.directory.isEmpty()) {
        QString movies = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
        if (movies.isEmpty())
            movies = QDir::homePath();
        m_config.recording.directory = QDir(movies).filePath(QStringLiteral("V-ACTA"));
    }

    return true;
}

bool SettingsManager::save(QString *error)
{
    QJsonObject audio;
    audio.insert(QStringLiteral("inputId"), m_config.audio.inputId);
    audio.insert(QStringLiteral("inputName"), m_config.audio.inputName);
    audio.insert(QStringLiteral("sampleRate"), m_config.audio.sampleRate);
    audio.insert(QStringLiteral("channels"), m_config.audio.channels);
    audio.insert(QStringLiteral("volume"), m_config.audio.volume);
    audio.insert(QStringLiteral("vuMeter"), m_config.audio.vuMeter);
    audio.insert(QStringLiteral("offsetMs"), m_config.audio.offsetMs);

    QJsonObject video;
    video.insert(QStringLiteral("deviceId"), m_config.video.deviceId);
    video.insert(QStringLiteral("deviceName"), m_config.video.deviceName);

    QJsonObject recording;
    recording.insert(QStringLiteral("format"), m_config.recording.format);
    recording.insert(QStringLiteral("codec"), m_config.recording.codec);
    recording.insert(QStringLiteral("quality"), m_config.recording.quality);
    recording.insert(QStringLiteral("directory"), m_config.recording.directory);
    recording.insert(QStringLiteral("fileNamePrefix"), m_config.recording.fileNamePrefix);
    recording.insert(QStringLiteral("fps"), m_config.recording.fps);
    recording.insert(QStringLiteral("resolution"), m_config.recording.resolution);

    QJsonObject videoDevices;
    for (auto it = m_config.videoDevices.constBegin();
         it != m_config.videoDevices.constEnd(); ++it) {
        QJsonObject format;
        format.insert(QStringLiteral("width"), it.value().format.width);
        format.insert(QStringLiteral("height"), it.value().format.height);
        format.insert(QStringLiteral("fps"), it.value().format.fps);
        format.insert(QStringLiteral("pixelFormat"), it.value().format.pixelFormat);

        QJsonObject object;
        object.insert(QStringLiteral("devicePath"), it.value().devicePath);
        object.insert(QStringLiteral("name"), it.value().name);
        object.insert(QStringLiteral("format"), format);
        videoDevices.insert(it.key(), object);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("audio"), audio);
    root.insert(QStringLiteral("video"), video);
    root.insert(QStringLiteral("recording"), recording);
    root.insert(QStringLiteral("videoDevices"), videoDevices);

    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }

    return true;
}
