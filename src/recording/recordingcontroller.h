#ifndef RECORDINGCONTROLLER_H
#define RECORDINGCONTROLLER_H

#include <QElapsedTimer>
#include <QObject>
#include <QSize>
#include <QString>

class AudioRecorder;
class CompositionView;
class FfmpegEncoder;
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
    void elapsedChanged(qint64 milliseconds);
    void frameDropped(qint64 total);
    void audioLevelsChanged(float leftDb, float rightDb);

private:
    void renderFrame();
    void updateElapsed();
    QSize outputSize() const;
    QString makeOutputPath(const QString &directory, const QString &prefix,
                           const QString &extension) const;
    bool muxAudioAndVideo(const QString &videoPath, const QString &audioPath,
                          const QString &outputPath, const QString &format,
                          QString *error) const;
    void cleanup();

    CompositionView *m_composition = nullptr;
    FfmpegEncoder *m_encoder = nullptr;
    AudioRecorder *m_audio = nullptr;

    QTimer *m_frameTimer = nullptr;
    QTimer *m_elapsedTimer = nullptr;
    QElapsedTimer m_clock;

    bool m_recording = false;
    bool m_paused = false;
    bool m_audioActive = false;
    bool m_starting = false;
    qint64 m_pausedMs = 0;
    qint64 m_frames = 0;

    QString m_monitorDeviceId;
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
