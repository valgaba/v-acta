#ifndef RECORDINGPANEL_H
#define RECORDINGPANEL_H

#include "recording/storageestimator.h"
#include "widgets/panel.h"

class Button;
class QLabel;
class QTimer;
class VuMeter;

/* Controles de grabacion: REC, pausa, detener, tiempo y datos del dispositivo.
   Los botones solo se habilitan cuando la captura esta disponible. */

class RecordingPanel : public Panel
{
    Q_OBJECT

public:
    explicit RecordingPanel(QWidget *parent = nullptr);
    ~RecordingPanel() override;

    void setCaptureAvailable(bool available);
    void setRecording(bool recording);
    void setPaused(bool paused);
    void setElapsed(qint64 milliseconds);
    void setDeviceName(const QString &name);
    void setResolution(const QString &resolution);
    void setFps(int fps);
    void setQuality(const QString &quality);
    void setStateText(const QString &text);
    void setLevels(float leftDb, float rightDb);
    void resetLevels();
    void setStorageInfo(const StorageInfo &info);
    void setCpuUsage(double percent);

signals:
    void recordRequested();
    void pauseRequested();
    void stopRequested();

private:
    void updateControls();
    void setRecordIcon(const QString &name);

    Button *m_record = nullptr;
    Button *m_pause = nullptr;
    Button *m_stop = nullptr;
    QLabel *m_time = nullptr;
    QLabel *m_state = nullptr;
    QLabel *m_device = nullptr;
    QLabel *m_resolution = nullptr;
    QLabel *m_fps = nullptr;
    QLabel *m_quality = nullptr;
    QLabel *m_storageTime = nullptr;
    QLabel *m_cpu = nullptr;
    VuMeter *m_vuMeter = nullptr;
    QTimer *m_blinkTimer = nullptr;
    bool m_captureAvailable = false;
    bool m_recording = false;
    bool m_blinkOn = true;
};

#endif // RECORDINGPANEL_H
