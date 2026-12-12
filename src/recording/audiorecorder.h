#ifndef AUDIORECORDER_H
#define AUDIORECORDER_H

#include <QAudioFormat>
#include <QFile>
#include <QObject>
#include <QString>

#include <atomic>

class QAudioSource;
class QIODevice;
class QTimer;

/* Entrada de audio persistente.

   La captura puede estar en dos modos independientes:
   - monitorizacion: la fuente esta abierta y entrega niveles al vumetro;
   - grabacion: ademas se escribe el PCM a un WAV.
   La monitorizacion sigue activa al detener o pausar la grabacion, de modo que
   el vumetro nunca se queda parado si hay una entrada seleccionada.

   Durante la grabacion la cabecera del WAV se actualiza cada segundo para que
   el archivo siga siendo valido si la aplicacion se interrumpe. */

class AudioRecorder : public QObject
{
    Q_OBJECT

public:
    explicit AudioRecorder(QObject *parent = nullptr);
    ~AudioRecorder() override;

    bool startMonitor(const QString &deviceId, int sampleRate, int channels,
                      int volume, QString *error);
    void stopMonitor();
    bool isMonitoring() const;

    bool startRecording(const QString &wavPath, QString *error);
    void stopRecording();
    void pauseRecording();
    void resumeRecording();
    bool isRecording() const;

    void setVolume(int volume);

    bool hasData() const;
    qint64 dataBytes() const;
    qint64 durationMs() const;
    int sampleRate() const;
    int channels() const;
    QString sampleFormatName() const;

signals:
    void errorOccurred(const QString &message);
    void levelsChanged(float leftDb, float rightDb);
    void firstSampleWritten(qint64 epochMs);

private:
    void readData();
    void writeHeader();
    void updateHeaderSizes();
    void finalize();
    void applyVolume(QByteArray &data) const;

    QAudioSource *m_source = nullptr;
    QIODevice *m_io = nullptr;
    QFile m_file;
    QAudioFormat m_format;
    QTimer *m_headerTimer = nullptr;
    std::atomic<qint64> m_dataBytes{0};
    int m_volume = 100;
    bool m_monitoring = false;
    bool m_recording = false;
    bool m_paused = false;
};

#endif // AUDIORECORDER_H
