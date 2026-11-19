#ifndef VIDEODEVICECONTROLSDIALOG_H
#define VIDEODEVICECONTROLSDIALOG_H

#include "capture/videodeviceinfo.h"
#include "widgets/dialogframe.h"

#include <QList>
#include <QString>

#include <functional>

class Button;
class QLabel;

/* Formulario flotante de controles de imagen.

   Se abre encima de la ventana de propiedades y usa deslizadores verticales,
   como un panel de ajuste de camara. Solo muestra los controles que el driver
   DirectShow expone. */

class VideoDeviceControlsDialog : public DialogFrame
{
    Q_OBJECT

public:
    using ApplyHandler = std::function<bool(const QString &controlId, int value,
                                            bool automatic, QString *)>;

    VideoDeviceControlsDialog(const QString &deviceName,
                              const QList<VideoControlInfo> &controls,
                              bool recording,
                              ApplyHandler applyHandler,
                              QWidget *parent = nullptr);
    ~VideoDeviceControlsDialog() override;

private:
    void applyControl(const QString &controlId, int value, bool automatic);
    void setStatus(const QString &text, bool error);

    QList<VideoControlInfo> m_controls;
    bool m_recording = false;
    ApplyHandler m_applyHandler;
    QLabel *m_status = nullptr;
    Button *m_closeButton = nullptr;
};

#endif // VIDEODEVICECONTROLSDIALOG_H
