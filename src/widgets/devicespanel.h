#ifndef DEVICESPANEL_H
#define DEVICESPANEL_H

#include "widgets/panel.h"

#include <QPoint>

class Button;
class Label;
class QListWidget;
class QListWidgetItem;

/* Panel de dispositivos de video.

   Enumera las camaras y capturadoras disponibles con Qt Multimedia y guarda la
   seleccion en config.json. La apertura de la camara y la previsualizacion se
   anaden en la fase de captura sobre esta misma seleccion. */

class DevicesPanel : public Panel
{
    Q_OBJECT

public:
    explicit DevicesPanel(QWidget *parent = nullptr);
    ~DevicesPanel() override;

    void refresh();
    void focusList();
    void selectDevice(const QString &id);
    QString selectedDeviceId() const;
    QString selectedDeviceName() const;

    void setCameraEnabled(bool enabled);
    bool isCameraEnabled() const;

signals:
    void deviceSelected(const QString &id, const QString &name);
    void deviceCountChanged(int count);
    void cameraToggleRequested();
    void propertiesRequested(const QString &devicePath, const QString &name);

private:
    void handleCurrentItem(QListWidgetItem *current);
    void showContextMenu(const QPoint &position);
    void emitPropertiesForCurrent();
    void updateControls();

    QListWidget *m_list = nullptr;
    Label *m_status = nullptr;
    Button *m_refresh = nullptr;
    Button *m_cameraButton = nullptr;
    Button *m_properties = nullptr;
    bool m_cameraEnabled = true;
};

#endif // DEVICESPANEL_H
