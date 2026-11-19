#include "widgets/devicespanel.h"
#include "widgets/button.h"
#include "widgets/label.h"

#include "core/SettingsManager.h"

#include <QAbstractItemView>
#include <QAction>
#include <QCameraDevice>
#include <QHBoxLayout>
#include <QIcon>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMediaDevices>
#include <QMenu>
#include <QSignalBlocker>
#include <QSize>
#include <QVBoxLayout>
#include <QWidget>

DevicesPanel::DevicesPanel(QWidget *parent) : Panel(tr("Dispositivos"), parent)
{
    bodyLayout()->setContentsMargins(8, 6, 8, 6);
    bodyLayout()->setSpacing(6);

    auto *topRow = new QHBoxLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(6);

    auto *hint = new Label(tr("Cámaras y capturadoras"), this);
    hint->setObjectName(QStringLiteral("SectionHint"));
    topRow->addWidget(hint);
    topRow->addStretch(1);

    m_cameraButton = new Button(this);
    m_cameraButton->setObjectName(QStringLiteral("CameraButton"));
    m_cameraButton->setCheckable(true);
    m_cameraButton->setChecked(true);
    m_cameraButton->SetIcon(QStringLiteral("camera.svg"));
    m_cameraButton->setIconSize(QSize(16, 16));
    m_cameraButton->setFixedSize(26, 24);
    m_cameraButton->setToolTip(tr("Desactivar cámara"));
    m_cameraButton->setAccessibleName(m_cameraButton->toolTip());
    topRow->addWidget(m_cameraButton);

    m_properties = new Button(this);
    m_properties->SetIcon(QStringLiteral("Settings.svg"));
    m_properties->setIconSize(QSize(16, 16));
    m_properties->setFixedSize(26, 24);
    m_properties->setToolTip(tr("Propiedades del dispositivo"));
    m_properties->setAccessibleName(m_properties->toolTip());
    m_properties->setEnabled(false);
    topRow->addWidget(m_properties);

    m_refresh = new Button(this);
    m_refresh->SetIcon(QStringLiteral("refresh.svg"));
    m_refresh->setIconSize(QSize(16, 16));
    m_refresh->setFixedSize(26, 24);
    m_refresh->setToolTip(tr("Actualizar lista de dispositivos"));
    m_refresh->setAccessibleName(m_refresh->toolTip());
    topRow->addWidget(m_refresh);

    bodyLayout()->addLayout(topRow);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("DeviceList"));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setIconSize(QSize(18, 18));
    m_list->setUniformItemSizes(false);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    bodyLayout()->addWidget(m_list, 1);

    m_status = new Label(this);
    m_status->setObjectName(QStringLiteral("SectionHint"));
    m_status->setWordWrap(false);
    bodyLayout()->addWidget(m_status);

    connect(m_refresh, &Button::clicked, this, &DevicesPanel::refresh);
    connect(m_cameraButton, &Button::clicked, this, &DevicesPanel::cameraToggleRequested);
    connect(m_properties, &Button::clicked, this, &DevicesPanel::emitPropertiesForCurrent);
    connect(m_list, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem *current, QListWidgetItem *) {
                handleCurrentItem(current);
            });
    connect(m_list, &QWidget::customContextMenuRequested,
            this, &DevicesPanel::showContextMenu);
    connect(m_list, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item) {
                if (!item)
                    return;
                m_list->setCurrentItem(item);
                emitPropertiesForCurrent();
            });

    refresh();
}

DevicesPanel::~DevicesPanel() = default;

void DevicesPanel::refresh()
{
    const QString previousId = selectedDeviceId();

    m_list->clear();

    const QList<QCameraDevice> cameras = QMediaDevices::videoInputs();
    for (const QCameraDevice &camera : cameras) {
        auto *item = new QListWidgetItem(QIcon(QStringLiteral(":/icons/camera.svg")),
                                         camera.description());
        item->setData(Qt::UserRole, QString::fromUtf8(camera.id()));
        m_list->addItem(item);
    }

    if (cameras.isEmpty()) {
        auto *item = new QListWidgetItem(tr("Sin dispositivos detectados"));
        item->setFlags(Qt::NoItemFlags);
        m_list->addItem(item);
    }

    if (cameras.isEmpty()) {
        m_status->setText(tr("No se detectan cámaras"));
    } else {
        m_status->setText(tr("%1 dispositivo(s)").arg(cameras.size()));
    }

    m_cameraButton->setEnabled(!cameras.isEmpty());

    QString desiredId = previousId;
    if (desiredId.isEmpty())
        desiredId = SettingsManager::instance().config().video.deviceId;

    if (!desiredId.isEmpty())
        selectDevice(desiredId);

    if (m_list->currentRow() < 0 && !cameras.isEmpty())
        m_list->setCurrentRow(0);

    updateControls();
    emit deviceCountChanged(cameras.size());
}

void DevicesPanel::focusList()
{
    m_list->setFocus(Qt::OtherFocusReason);
}

void DevicesPanel::selectDevice(const QString &id)
{
    if (id.isEmpty())
        return;

    for (int row = 0; row < m_list->count(); ++row) {
        if (m_list->item(row)->data(Qt::UserRole).toString() == id) {
            m_list->setCurrentRow(row);
            return;
        }
    }
}

QString DevicesPanel::selectedDeviceId() const
{
    if (!m_list->currentItem())
        return QString();
    return m_list->currentItem()->data(Qt::UserRole).toString();
}

QString DevicesPanel::selectedDeviceName() const
{
    if (!m_list->currentItem())
        return QString();
    if (m_list->currentItem()->data(Qt::UserRole).toString().isEmpty())
        return QString();
    return m_list->currentItem()->text();
}

void DevicesPanel::setCameraEnabled(bool enabled)
{
    if (m_cameraEnabled == enabled)
        return;

    m_cameraEnabled = enabled;

    const QSignalBlocker blocker(m_cameraButton);
    m_cameraButton->setChecked(enabled);
    m_cameraButton->SetIcon(enabled ? QStringLiteral("camera.svg")
                                    : QStringLiteral("camera-off.svg"));
    m_cameraButton->setToolTip(enabled ? tr("Desactivar cámara") : tr("Activar cámara"));
    m_cameraButton->setAccessibleName(m_cameraButton->toolTip());
}

bool DevicesPanel::isCameraEnabled() const
{
    return m_cameraEnabled;
}

void DevicesPanel::showContextMenu(const QPoint &position)
{
    QListWidgetItem *item = m_list->itemAt(position);
    if (!item || item->data(Qt::UserRole).toString().isEmpty())
        return;

    m_list->setCurrentItem(item);

    QMenu menu(this);
    QAction *properties = menu.addAction(
        QIcon(QStringLiteral(":/icons/Settings.svg")), tr("Propiedades…"));
    properties->setEnabled(!selectedDeviceId().isEmpty());
    menu.addSeparator();
    QAction *refreshAction = menu.addAction(
        QIcon(QStringLiteral(":/icons/refresh.svg")), tr("Actualizar dispositivos"));

    QAction *chosen = menu.exec(m_list->viewport()->mapToGlobal(position));
    if (chosen == properties)
        emitPropertiesForCurrent();
    else if (chosen == refreshAction)
        refresh();
}

void DevicesPanel::emitPropertiesForCurrent()
{
    const QString devicePath = selectedDeviceId();
    if (devicePath.isEmpty())
        return;

    emit propertiesRequested(devicePath, selectedDeviceName());
}

void DevicesPanel::updateControls()
{
    if (m_properties)
        m_properties->setEnabled(!selectedDeviceId().isEmpty());
}

void DevicesPanel::handleCurrentItem(QListWidgetItem *current)
{
    if (!current) {
        updateControls();
        return;
    }

    const QString id = current->data(Qt::UserRole).toString();
    if (id.isEmpty()) {
        updateControls();
        return;
    }

    AppConfig &config = SettingsManager::instance().config();
    config.video.deviceId = id;
    config.video.deviceName = current->text();
    SettingsManager::instance().save();

    updateControls();
    emit deviceSelected(id, current->text());
}
