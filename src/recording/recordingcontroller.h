#ifndef RECORDINGCONTROLLER_H
#define RECORDINGCONTROLLER_H

#include "recording/recordingdiagnostics.h"
#include "capture/videodeviceinfo.h"

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

class AudioRecorder;
class CompositionView;
class FfmpegEncoder;
class QThread;
class QTimer;

/* Coordina la grabación completa: renderiza la composición a la resolución de
   salida, alimenta a FFmpeg, captura el audio elegido y mezcla ambos al
   detener. La pausa detiene video y audio para que el tiempo en pausa no
   aparezca en el archivo. */

class RecordingController : public QObject
{
    Q_OBJECT

public:
    explicit RecordingController(CompositionView *composition, QObject *parent = nullptr);
    ~RecordingController() override;

    bool isRecording() const;
    bool isPaused() const;
    QString lastLogPath() const;
    void setCaptureBackendName(const QString &backendName);
    void setInputFormat(const VideoFormatInfo &format);

    bool refreshAudioMonitor(QString *error = nullptr);
    void stopAudioMonitor();

    static bool isAvailable();
    static QString ffmpegPath();

public slots:
    void start();
    void togglePause();
    void stop();

signals:
    void started();
    void paused();
    void resumed();
    void stopped(const QString &filePath);
    void errorOccurred(const QString &message);
    void warningOccurred(const QString &message);
    void elapsedChanged(qint64 milliseconds);
    void frameDropped(qint64 total);
    void audioLevelsChanged(float leftDb, float rightDb);
    void storageBytesChanged(qint64 bytes, qint64 elapsedMs);

private:
    void renderFrame();
    void updateElapsed();
    qint64 activeElapsedUs() const;
    qint64 targetFrames(bool includeCurrent) const;
    bool fillToTarget(qint64 target, QString *error);
    void logProgress();
    bool audioStartMonitor(const QString &deviceId, int sampleRate, int channels,
                           int volume, QString *error);
    void audioStopMonitor();
    bool audioIsMonitoring() const;
    bool audioStartRecording(const QString &path, QString *error);
    void audioStopRecording();
    void audioPauseRecording();
    void audioResumeRecording();
    void audioSetVolume(int volume);
    QSize outputSize() const;
    QString makeOutputPath(const QString &directory, const QString &prefix,
                           const QString &extension) const;
    bool muxAudioAndVideo(const QString &videoPath, const QString &audioPath,
                          const QString &outputPath, const QString &format,
                          qint64 audioOffsetMs, double audioTempo, QString *error) const;
    void cleanup(bool removeTemps = true);

    CompositionView *m_composition = nullptr;
    FfmpegEncoder *m_encoder = nullptr;
    AudioRecorder *m_audio = nullptr;
    QThread *m_audioThread = nullptr;

    QTimer *m_frameTimer = nullptr;
    QTimer *m_elapsedTimer = nullptr;
    QElapsedTimer m_clock;

    bool m_recording = false;
    bool m_paused = false;
    bool m_audioActive = false;
    bool m_starting = false;
    qint64 m_pausedUs = 0;
    qint64 m_framesSent = 0;
    qint64 m_duplicatedFrames = 0;
    qint64 m_droppedFrames = 0;
    qint64 m_renderCount = 0;
    qint64 m_renderTotalUs = 0;
    qint64 m_renderMaxUs = 0;
    qint64 m_videoStartMs = -1;
    qint64 m_audioStartMs = -1;
    qint64 m_audioStopMs = -1;
    qint64 m_lastLoggedSecond = -1;
    qint64 m_lastStorageCheckMs = -1;
    bool m_storageWarned = false;
    bool m_stopping = false;
    QImage m_lastFrame;
    RecordingDiagnostics m_diagnostics;

    QString m_monitorDeviceId;
    QString m_captureBackendName;
    VideoFormatInfo m_inputFormat;
    int m_monitorSampleRate = 0;
    int m_monitorChannels = 0;

    QSize m_size;
    int m_fps = 30;
    QString m_format;
    QString m_output;
    QString m_videoTemp;
    QString m_audioTemp;
};

#endif // RECORDINGCONTROLLER_H
