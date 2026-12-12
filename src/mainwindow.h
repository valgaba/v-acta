#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QList>
#include <QMainWindow>
#include <QPoint>
#include <QString>

#include "core/cpuusage.h"

class QAction;
class QCloseEvent;
class QLabel;
class QMediaDevices;
class QProgressDialog;
class QSplitter;
class QTimer;
class Panel;
class DevicesPanel;
class LayersPanel;
class PreviewPanel;
class PropertiesPanel;
class RecordingPanel;
class RecordingController;
class TextOverlayItem;
class VideoDeviceManager;

/* Ventana principal de V-ACTA.

   Reproduce la organizacion de RADIT: menus creados a mano y paneles propios
   dentro de QSplitter anidados. El lienzo central mezcla el video con las capas
   de composicion. */

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildWorkspace();
    void buildMenuBar();
    void buildStatusBar();
    void applySettings();
    void resetInterface();
    void saveInterface() const;
    void restoreInterface();
    void showPanel(Panel *panel);
    void onDeviceSelected(const QString &id, const QString &name);
    void handleAudioDeviceSelected(const QString &id, const QString &name);
    void openDeviceProperties(const QString &devicePath, const QString &name);
    void openOptions();
    void startCapture();
    void stopCapture();
    void handleCaptureError(const QString &message);
    void updateRecordingBackendInfo();
    void updateStorageInfo();
    void checkInterruptedRecordings();
    void addTextLayer();
    void addImageLayer();
    void addClockLayer();
    void editTextLayer(TextOverlayItem *item);
    void showCompositionMenu(const QPoint &globalPosition);
    void setCameraMuted(bool muted);
    void updateRecordingActions();
    bool isRecordingNow() const;

    QSplitter *m_mainSplitter = nullptr;
    QSplitter *m_topSplitter = nullptr;
    QSplitter *m_rightSplitter = nullptr;

    DevicesPanel *m_devicesPanel = nullptr;
    PreviewPanel *m_previewPanel = nullptr;
    PropertiesPanel *m_propertiesPanel = nullptr;
    LayersPanel *m_layersPanel = nullptr;
    RecordingPanel *m_recordingPanel = nullptr;
    RecordingController *m_recording = nullptr;

    QAction *m_startRecordingAction = nullptr;
    QAction *m_pauseRecordingAction = nullptr;
    QAction *m_stopRecordingAction = nullptr;

    QList<QAction *> m_panelActions;

    VideoDeviceManager *m_capture = nullptr;
    QString m_activeDeviceId;
    int m_captureRetries = 0;
    bool m_cameraMuted = false;
    bool m_stoppingCapture = false;
    bool m_closing = false;

    QLabel *m_statusState = nullptr;
    QLabel *m_statusFps = nullptr;
    QLabel *m_statusDevice = nullptr;

    QTimer *m_storageTimer = nullptr;
    QTimer *m_cpuTimer = nullptr;
    QTimer *m_volumeSaveTimer = nullptr;
    QProgressDialog *m_finishDialog = nullptr;
    QMediaDevices *m_mediaDevices = nullptr;
    CpuUsageMonitor m_cpuMonitor;
    qint64 m_storageMeasuredBytes = 0;
    qint64 m_storageMeasuredMs = 0;
};

#endif // MAINWINDOW_H
