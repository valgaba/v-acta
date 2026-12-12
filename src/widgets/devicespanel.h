#ifndef DEVICESPANEL_H
#define DEVICESPANEL_H

#include "widgets/panel.h"

#include <QPoint>

class Button;
class Label;
class QComboBox;
class QFrame;
class QListWidget;
class QListWidgetItem;

/* Panel de dispositivos de entrada.

   Enumera las camaras y capturadoras y, debajo, la entrada de audio en un
   desplegable. La camara se guarda en config.video y el audio en config.audio;
   la ventana principal decide si el cambio se aplica (por ejemplo, no se
   permite cambiar de audio durante una grabacion). */

class DevicesPanel : public Panel
{
    Q_OBJECT

public:
    explicit DevicesPanel(QWidget *parent = nullptr);
    ~DevicesPanel() override;

    void refresh();
    void refreshAudioDevices();
    void focusList();
    void selectDevice(const QString &id);
    QString selectedDeviceId() const;
    QString selectedDeviceName() const;
    void selectAudioDevice(const QString &id);
    QString selectedAudioDeviceId() const;

    void setCameraEnabled(bool enabled);
    bool isCameraEnabled() const;

signals:
    void deviceSelected(const QString &id, const QString &name);
    void audioDeviceSelected(const QString &id, const QString &name);
    void deviceCountChanged(int count);
    void cameraToggleRequested();
    void propertiesRequested(const QString &devicePath, const QString &name);

private:
    void handleCurrentItem(QListWidgetItem *current);
    void showContextMenu(const QPoint &position);
    void emitPropertiesForCurrent();
    void updateControls();
    void updateAudioToolTip();

    QListWidget *m_list = nullptr;
    Label *m_status = nullptr;
    Label *m_audioHint = nullptr;
    QFrame *m_audioFrame = nullptr;
    QComboBox *m_audioCombo = nullptr;
    Button *m_refresh = nullptr;
    Button *m_cameraButton = nullptr;
    Button *m_properties = nullptr;
    bool m_cameraEnabled = true;
};

#endif // DEVICESPANEL_H
