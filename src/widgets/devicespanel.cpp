#include "widgets/devicespanel.h"
#include "widgets/button.h"
#include "widgets/label.h"

#include "core/SettingsManager.h"

#include <QAbstractItemView>
#include <QAction>
#include <QAudioDevice>
#include <QCameraDevice>
#include <QComboBox>
#include <QFrame>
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

    // Mitad inferior del panel: la entrada de audio dentro de un marco con el
    // mismo borde que la lista de camaras.
    m_audioFrame = new QFrame(this);
    m_audioFrame->setObjectName(QStringLiteral("DeviceFrame"));
    auto *audioFrameLayout = new QVBoxLayout(m_audioFrame);
    audioFrameLayout->setContentsMargins(8, 6, 8, 6);
    audioFrameLayout->setSpacing(4);

    m_audioHint = new Label(tr("Entradas de audio"), m_audioFrame);
    m_audioHint->setObjectName(QStringLiteral("SectionHint"));
    audioFrameLayout->addWidget(m_audioHint);

    m_audioCombo = new QComboBox(m_audioFrame);
    m_audioCombo->setObjectName(QStringLiteral("Combo"));
    m_audioCombo->setToolTip(tr("Entrada de audio de la grabación"));
    m_audioCombo->setAccessibleName(tr("Entrada de audio de la grabación"));
    audioFrameLayout->addWidget(m_audioCombo);

    audioFrameLayout->addStretch(1);

    auto *audioNote = new Label(tr("Se graba junto con el vídeo"), m_audioFrame);
    audioNote->setObjectName(QStringLiteral("SectionHint"));
    audioNote->setWordWrap(true);
    audioFrameLayout->addWidget(audioNote);

    bodyLayout()->addWidget(m_audioFrame, 1);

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
    connect(m_audioCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                updateAudioToolTip();
                const QString id = selectedAudioDeviceId();
                emit audioDeviceSelected(id, id.isEmpty() ? QString()
                                                          : m_audioCombo->currentText());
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

    refreshAudioDevices();

    updateControls();
    emit deviceCountChanged(cameras.size());
}

void DevicesPanel::refreshAudioDevices()
{
    if (!m_audioCombo)
        return;

    const AppConfig config = SettingsManager::instance().config();
    const QList<QAudioDevice> devices = QMediaDevices::audioInputs();

    const QSignalBlocker blocker(m_audioCombo);

    m_audioCombo->clear();
    m_audioCombo->addItem(tr("Sin audio"), QString());

    for (const QAudioDevice &device : devices)
        m_audioCombo->addItem(device.description(), QString::fromUtf8(device.id()));

    bool missing = false;
    if (!config.audio.inputId.isEmpty()
        && m_audioCombo->findData(config.audio.inputId) < 0) {
        // La entrada guardada ya no esta conectada: se muestra igualmente para
        // no perder la seleccion si vuelve a aparecer.
        m_audioCombo->addItem(tr("%1 (no disponible)")
                                  .arg(config.audio.inputName.isEmpty()
                                           ? tr("Entrada de audio")
                                           : config.audio.inputName),
                              config.audio.inputId);
        missing = true;
    }

    const int index = m_audioCombo->findData(config.audio.inputId);
    m_audioCombo->setCurrentIndex(index >= 0 ? index : 0);

    // El desplegable se abre mas ancho que el control para leer los nombres.
    m_audioCombo->view()->setMinimumWidth(320);

    if (missing)
        m_audioHint->setText(tr("Entradas de audio (no disponible)"));
    else if (devices.isEmpty())
        m_audioHint->setText(tr("Sin entradas de audio"));
    else
        m_audioHint->setText(tr("Entradas de audio"));

    updateAudioToolTip();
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

void DevicesPanel::selectAudioDevice(const QString &id)
{
    if (!m_audioCombo)
        return;

    const int index = m_audioCombo->findData(id);
    if (index < 0)
        return;

    const QSignalBlocker blocker(m_audioCombo);
    m_audioCombo->setCurrentIndex(index);
    updateAudioToolTip();
}

QString DevicesPanel::selectedAudioDeviceId() const
{
    if (!m_audioCombo)
        return QString();
    return m_audioCombo->currentData().toString();
}

void DevicesPanel::updateAudioToolTip()
{
    if (!m_audioCombo)
        return;

    const QString id = selectedAudioDeviceId();
    m_audioCombo->setToolTip(
        id.isEmpty() ? tr("Grabación sin audio")
                     : tr("Entrada de audio: %1").arg(m_audioCombo->currentText()));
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
