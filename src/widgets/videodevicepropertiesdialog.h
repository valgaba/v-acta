#ifndef VIDEODEVICEPROPERTIESDIALOG_H
#define VIDEODEVICEPROPERTIESDIALOG_H

#include "capture/videodeviceinfo.h"
#include "widgets/dialogframe.h"

#include <QImage>
#include <QList>
#include <QString>

#include <functional>

class Button;
class QComboBox;
class QFormLayout;
class QLabel;
class QResizeEvent;
class QScrollArea;
class QVBoxLayout;
class QWidget;

/* Ventana de propiedades del dispositivo, con una organizacion inspirada en
   OBS: vista previa arriba, dispositivo, resolucion/FPS/formato y botones
   abajo. No muestra informacion interna ni controles que Qt no pueda aplicar. */

class VideoDevicePropertiesDialog : public DialogFrame
{
    Q_OBJECT

public:
    using ApplyHandler = std::function<bool(const QString &devicePath,
                                            const VideoFormatInfo &format,
                                            QString *)>;
    using FormatsProvider =
        std::function<QList<VideoFormatInfo>(const QString &devicePath)>;
    using ControlsProvider =
        std::function<QList<VideoControlInfo>(const QString &devicePath)>;
    using ControlApplyHandler =
        std::function<bool(const QString &devicePath, const QString &controlId,
                           int value, bool automatic, QString *)>;

    VideoDevicePropertiesDialog(const VideoDeviceInfo &device,
                                const QList<VideoFormatInfo> &formats,
                                const VideoFormatInfo &currentFormat,
                                bool recording,
                                ApplyHandler applyHandler,
                                FormatsProvider formatsProvider = {},
                                ControlsProvider controlsProvider = {},
                                ControlApplyHandler controlApplyHandler = {},
                                const QSize &canvasSize = QSize(),
                                QWidget *parent = nullptr);
    ~VideoDevicePropertiesDialog() override;

    void setPreviewFrame(const QImage &image);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void buildUi();
    void reloadDevice(const QString &devicePath);
    void rebuildPixels();
    void rebuildFps();
    void setCurrentFormat(const VideoFormatInfo &format);
    VideoFormatInfo selectedFormat() const;
    QString currentDevicePath() const;
    bool applySelection();
    void openControlsDialog();
    void refreshControlsButton();
    void updateSummary();
    void updatePreviewPixmap();
    void setStatus(const QString &text, bool error);

    VideoDeviceInfo m_device;
    QString m_devicePath;
    QList<VideoFormatInfo> m_formats;
    VideoFormatInfo m_initialFormat;
    VideoFormatInfo m_currentFormat;
    bool m_recording = false;
    bool m_updating = false;
    int m_outputFps = 30;
    QSize m_canvasSize;
    ApplyHandler m_applyHandler;
    FormatsProvider m_formatsProvider;
    ControlsProvider m_controlsProvider;
    ControlApplyHandler m_controlApplyHandler;
    QImage m_previewImage;

    QLabel *m_preview = nullptr;
    QComboBox *m_deviceCombo = nullptr;
    QComboBox *m_resolution = nullptr;
    QComboBox *m_pixelFormat = nullptr;
    QComboBox *m_fps = nullptr;
    QLabel *m_summary = nullptr;
    QLabel *m_relationship = nullptr;
    QLabel *m_status = nullptr;
    Button *m_defaultsButton = nullptr;
    Button *m_controlsButton = nullptr;
    Button *m_applyButton = nullptr;
    Button *m_okButton = nullptr;
    Button *m_cancelButton = nullptr;
};

#endif // VIDEODEVICEPROPERTIESDIALOG_H
