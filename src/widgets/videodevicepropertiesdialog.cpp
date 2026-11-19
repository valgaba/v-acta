#include "widgets/videodevicepropertiesdialog.h"

#include "capture/videoconfigurationservice.h"
#include "capture/videodevicepropertiesservice.h"
#include "capture/videodevicesettingsstore.h"
#include "core/SettingsManager.h"
#include "widgets/button.h"
#include "widgets/videodevicecontrolsdialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QSize>
#include <QSizePolicy>
#include <QSlider>
#include <QSpinBox>
#include <QStringList>
#include <QVBoxLayout>
#include <QWidget>

#include <utility>

namespace {

QString resolutionKey(const QSize &size)
{
    return QStringLiteral("%1x%2").arg(size.width()).arg(size.height());
}

QSize keyResolution(const QString &key)
{
    const QStringList parts = key.split(QLatin1Char('x'));
    if (parts.size() != 2)
        return QSize();
    return QSize(parts.at(0).toInt(), parts.at(1).toInt());
}

} // namespace

VideoDevicePropertiesDialog::VideoDevicePropertiesDialog(
    const VideoDeviceInfo &device,
    const QList<VideoFormatInfo> &formats,
    const VideoFormatInfo &currentFormat,
    bool recording,
    ApplyHandler applyHandler,
    FormatsProvider formatsProvider,
    ControlsProvider controlsProvider,
    ControlApplyHandler controlApplyHandler,
    const QSize &canvasSize,
    QWidget *parent)
    : DialogFrame(tr("Propiedades para '%1'").arg(device.name), parent),
      m_device(device),
      m_devicePath(device.devicePath),
      m_formats(formats),
      m_initialFormat(currentFormat),
      m_currentFormat(currentFormat),
      m_recording(recording),
      m_canvasSize(canvasSize),
      m_applyHandler(std::move(applyHandler)),
      m_formatsProvider(std::move(formatsProvider)),
      m_controlsProvider(std::move(controlsProvider)),
      m_controlApplyHandler(std::move(controlApplyHandler))
{
    setObjectName(QStringLiteral("VideoDevicePropertiesDialog"));
    resize(860, 680);
    buildUi();
}

VideoDevicePropertiesDialog::~VideoDevicePropertiesDialog() = default;

void VideoDevicePropertiesDialog::buildUi()
{
    m_preview = new QLabel(contentWidget());
    m_preview->setObjectName(QStringLiteral("DevicePreview"));
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumHeight(300);
    m_preview->setMaximumHeight(300);
    m_preview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_preview->setText(tr("Sin señal de vídeo"));
    m_preview->setStyleSheet(QStringLiteral(
        "background-color: #0d0d16; border: 1px solid #2b2b42; color: #6f7890;"));
    contentLayout()->addWidget(m_preview);

    auto *scroll = new QScrollArea(contentWidget());
    scroll->setObjectName(QStringLiteral("DevicePropertiesScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *formHost = new QWidget;
    formHost->setObjectName(QStringLiteral("DevicePropertiesForm"));
    auto *form = new QFormLayout(formHost);
    form->setContentsMargins(4, 4, 4, 4);
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(8);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_deviceCombo = new QComboBox(formHost);
    m_deviceCombo->setObjectName(QStringLiteral("Combo"));
    m_deviceCombo->setMinimumWidth(320);

    const QList<VideoDeviceInfo> devices = VideoDevicePropertiesService::devices();
    {
        const QSignalBlocker blocker(m_deviceCombo);
        for (const VideoDeviceInfo &info : devices)
            m_deviceCombo->addItem(info.name, info.devicePath);

        int index = m_deviceCombo->findData(m_devicePath);
        if (index < 0 && !m_device.name.isEmpty()) {
            m_deviceCombo->addItem(m_device.name, m_devicePath);
            index = m_deviceCombo->count() - 1;
        }
        if (index >= 0)
            m_deviceCombo->setCurrentIndex(index);
    }
    form->addRow(tr("Dispositivo"), m_deviceCombo);

    m_resolution = new QComboBox(formHost);
    m_resolution->setObjectName(QStringLiteral("Combo"));
    m_resolution->setMinimumWidth(320);
    form->addRow(tr("Resolución de entrada"), m_resolution);

    m_fps = new QComboBox(formHost);
    m_fps->setObjectName(QStringLiteral("Combo"));
    form->addRow(tr("FPS de entrada"), m_fps);

    m_pixelFormat = new QComboBox(formHost);
    m_pixelFormat->setObjectName(QStringLiteral("Combo"));
    form->addRow(tr("Formato de entrada"), m_pixelFormat);

    m_summary = new QLabel(formHost);
    m_summary->setObjectName(QStringLiteral("SectionHint"));
    m_summary->setWordWrap(true);
    form->addRow(tr("Entrada de cámara"), m_summary);

    m_relationship = new QLabel(formHost);
    m_relationship->setObjectName(QStringLiteral("VideoRelationship"));
    m_relationship->setWordWrap(true);
    form->addRow(tr("Relación con grabación"), m_relationship);

    auto *hint = new QLabel(
        tr("La vista previa usa la captura activa, sin abrir otra cámara. "
           "Los controles de imagen se abren en un formulario aparte. "
           "La página del fabricante se añadirá más adelante."),
        formHost);
    hint->setObjectName(QStringLiteral("SectionHint"));
    hint->setWordWrap(true);
    form->addRow(hint);

    scroll->setWidget(formHost);
    contentLayout()->addWidget(scroll, 1);

    m_status = new QLabel(contentWidget());
    m_status->setObjectName(QStringLiteral("SectionHint"));
    m_status->setWordWrap(true);
    m_status->setMinimumHeight(30);
    contentLayout()->addWidget(m_status);

    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(8);

    m_defaultsButton = new Button(this);
    m_defaultsButton->setText(tr("Por defecto"));
    m_defaultsButton->setFixedSize(104, 26);
    m_defaultsButton->setToolTip(
        tr("Selecciona el formato preferido de V-ACTA "
           "(1920×1080 a 25 fps si la cámara lo admite)"));
    buttons->addWidget(m_defaultsButton);

    m_controlsButton = new Button(this);
    m_controlsButton->setText(tr("Controles de imagen…"));
    m_controlsButton->setFixedSize(140, 26);
    m_controlsButton->setToolTip(
        tr("Abrir el formulario de controles de imagen"));
    buttons->addWidget(m_controlsButton);
    buttons->addStretch(1);

    m_applyButton = new Button(this);
    m_applyButton->setText(tr("Aplicar"));
    m_applyButton->setFixedSize(86, 26);
    buttons->addWidget(m_applyButton);

    m_okButton = new Button(this);
    m_okButton->setText(tr("Aceptar"));
    m_okButton->setObjectName(QStringLiteral("SaveOptions"));
    m_okButton->setFixedSize(86, 26);
    buttons->addWidget(m_okButton);

    m_cancelButton = new Button(this);
    m_cancelButton->setText(tr("Cancelar"));
    m_cancelButton->setFixedSize(86, 26);
    buttons->addWidget(m_cancelButton);

    contentLayout()->addLayout(buttons);

    connect(m_cancelButton, &Button::clicked, this, &QWidget::close);
    connect(m_applyButton, &Button::clicked, this, [this]() {
        applySelection();
    });
    connect(m_okButton, &Button::clicked, this, [this]() {
        if (applySelection())
            accept();
    });
    connect(m_defaultsButton, &Button::clicked, this, [this]() {
        VideoFormatInfo format =
            VideoConfigurationService::recommendedInput(m_formats);
        if (!format.isValid()) {
            format = VideoDevicePropertiesService::defaultFormat(
                currentDevicePath());
        }
        if (format.isValid()) {
            setCurrentFormat(format);
            setStatus(tr("Formato preferido de V-ACTA seleccionado. "
                         "Pulsa Aplicar o Aceptar para usarlo."),
                      false);
        }
    });
    connect(m_controlsButton, &Button::clicked, this,
            &VideoDevicePropertiesDialog::openControlsDialog);

    connect(m_deviceCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
                if (!m_updating)
                    reloadDevice(currentDevicePath());
            });
    connect(m_resolution, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
                if (m_updating)
                    return;
                rebuildPixels();
                rebuildFps();
                updateSummary();
            });
    connect(m_pixelFormat, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
                if (m_updating)
                    return;
                rebuildFps();
                updateSummary();
            });
    connect(m_fps, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
                if (!m_updating)
                    updateSummary();
            });

    if (m_recording) {
        m_deviceCombo->setEnabled(false);
        m_resolution->setEnabled(false);
        m_fps->setEnabled(false);
        m_pixelFormat->setEnabled(false);
        m_defaultsButton->setEnabled(false);
        m_applyButton->setEnabled(false);
        m_okButton->setEnabled(false);
        setStatus(tr("Detén la grabación para cambiar el formato del dispositivo."), true);
    } else if (m_formats.isEmpty()) {
        m_defaultsButton->setEnabled(false);
        m_applyButton->setEnabled(false);
        m_okButton->setEnabled(false);
        setStatus(tr("La cámara no ha devuelto ningún formato utilizable."), true);
    }

    const int configuredOutputFps =
        SettingsManager::instance().config().recording.fps;
    m_outputFps = configuredOutputFps > 0
        ? configuredOutputFps
        : qMax(1, qRound(m_currentFormat.maxFrameRate));
    setCurrentFormat(m_currentFormat);
    refreshControlsButton();

    if (!m_recording && !m_formats.isEmpty()) {
        setStatus(tr("La vista previa corresponde a la captura activa. "
                     "Selecciona el formato y aplica el cambio."),
                  false);
    }
}

void VideoDevicePropertiesDialog::setPreviewFrame(const QImage &image)
{
    m_previewImage = image;
    updatePreviewPixmap();
}

void VideoDevicePropertiesDialog::resizeEvent(QResizeEvent *event)
{
    DialogFrame::resizeEvent(event);
    updatePreviewPixmap();
}

void VideoDevicePropertiesDialog::updatePreviewPixmap()
{
    if (!m_preview)
        return;

    if (m_previewImage.isNull()) {
        m_preview->setPixmap(QPixmap());
        m_preview->setText(tr("Sin señal de vídeo"));
        return;
    }

    const QSize target = m_preview->size();
    if (target.isEmpty())
        return;

    m_preview->setText(QString());
    m_preview->setPixmap(QPixmap::fromImage(m_previewImage)
                             .scaled(target, Qt::KeepAspectRatio,
                                     Qt::SmoothTransformation));
}

QString VideoDevicePropertiesDialog::currentDevicePath() const
{
    if (m_deviceCombo && m_deviceCombo->currentIndex() >= 0)
        return m_deviceCombo->currentData().toString();
    return m_devicePath;
}

void VideoDevicePropertiesDialog::reloadDevice(const QString &devicePath)
{
    if (devicePath.isEmpty() || devicePath == m_devicePath)
        return;

    const VideoDeviceInfo info = VideoDevicePropertiesService::device(devicePath);
    if (!info.isValid()) {
        setStatus(tr("El dispositivo seleccionado ya no está disponible."), true);
        return;
    }

    m_device = info;
    m_devicePath = devicePath;
    m_formats = m_formatsProvider
        ? m_formatsProvider(devicePath)
        : VideoDevicePropertiesService::formats(devicePath);
    if (m_formats.isEmpty())
        m_formats = VideoDevicePropertiesService::formats(devicePath);
    setTitle(tr("Propiedades para '%1'").arg(info.name));

    if (m_formats.isEmpty()) {
        m_initialFormat = VideoFormatInfo();
        m_currentFormat = VideoFormatInfo();
        m_resolution->clear();
        m_pixelFormat->clear();
        m_fps->clear();
        m_defaultsButton->setEnabled(false);
        m_applyButton->setEnabled(false);
        m_okButton->setEnabled(false);
        m_summary->setText(tr("Sin formato disponible."));
        refreshControlsButton();
        setStatus(tr("La cámara seleccionada no ha devuelto formatos."), true);
        return;
    }

    VideoFormatInfo current = VideoDevicePropertiesService::formatFromConfig(
        devicePath, VideoDeviceSettingsStore::instance().formatFor(devicePath));
    if (!current.isValid())
        current = VideoDevicePropertiesService::defaultFormat(devicePath);

    m_initialFormat = current;
    m_currentFormat = current;
    setCurrentFormat(current);

    m_defaultsButton->setEnabled(!m_recording);
    m_applyButton->setEnabled(!m_recording);
    m_okButton->setEnabled(!m_recording);
    refreshControlsButton();
    setStatus(tr("Dispositivo seleccionado. La vista previa sigue mostrando "
                 "la captura activa hasta aplicar el cambio."),
              false);
}

void VideoDevicePropertiesDialog::rebuildPixels()
{
    const QSignalBlocker blocker(m_pixelFormat);
    const QSize resolution = keyResolution(m_resolution->currentData().toString());
    const QString previous = m_pixelFormat->currentData().toString();

    m_pixelFormat->clear();

    QSet<QString> seen;
    QStringList names;
    for (const VideoFormatInfo &format : m_formats) {
        if (format.resolution != resolution)
            continue;
        if (seen.contains(format.pixelFormatName))
            continue;
        seen.insert(format.pixelFormatName);
        names.append(format.pixelFormatName);
    }

    names.sort(Qt::CaseInsensitive);
    for (const QString &name : names)
        m_pixelFormat->addItem(name, name);

    int index = m_pixelFormat->findData(previous);
    if (index < 0 && !names.isEmpty())
        index = 0;
    m_pixelFormat->setCurrentIndex(index);
}

void VideoDevicePropertiesDialog::rebuildFps()
{
    const QSignalBlocker blocker(m_fps);
    const QSize resolution = keyResolution(m_resolution->currentData().toString());
    const QString pixel = m_pixelFormat->currentData().toString();
    const QString previousKey = m_currentFormat.key();

    m_fps->clear();

    QList<int> candidates;
    for (int index = 0; index < m_formats.size(); ++index) {
        const VideoFormatInfo &format = m_formats.at(index);
        if (format.resolution != resolution)
            continue;
        if (!pixel.isEmpty() && format.pixelFormatName != pixel)
            continue;
        candidates.append(index);
    }

    if (candidates.isEmpty()) {
        m_summary->setText(tr("Sin formato disponible para esta combinación."));
        return;
    }

    m_fps->addItem(
        tr("Emparejar con los FPS de salida (seleccionar: %1)").arg(m_outputFps),
        -1);
    m_fps->addItem(tr("FPS máximos"), -2);

    QSet<int> seenFps;
    for (int index : candidates) {
        const VideoFormatInfo &format = m_formats.at(index);
        const int roundedFps = qRound(format.maxFrameRate);
        if (seenFps.contains(roundedFps))
            continue;
        seenFps.insert(roundedFps);

        m_fps->addItem(QString::number(roundedFps), index);
        m_fps->setItemData(m_fps->count() - 1, format.key(),
                           Qt::UserRole + 1);
    }

    int selected = 0;
    for (int item = 0; item < m_fps->count(); ++item) {
        if (m_fps->itemData(item, Qt::UserRole + 1).toString() == previousKey) {
            selected = item;
            break;
        }
    }
    m_fps->setCurrentIndex(selected);
}

void VideoDevicePropertiesDialog::setCurrentFormat(const VideoFormatInfo &format)
{
    if (m_formats.isEmpty())
        return;

    m_updating = true;

    VideoFormatInfo target = format;
    if (!target.isValid()) {
        target = m_formats.first();
        for (const VideoFormatInfo &candidate : m_formats) {
            if (candidate.key() == m_initialFormat.key()) {
                target = candidate;
                break;
            }
        }
    }

    {
        const QSignalBlocker blocker(m_resolution);
        m_resolution->clear();

        QSet<QString> seen;
        QStringList keys;
        for (const VideoFormatInfo &candidate : m_formats) {
            const QString key = resolutionKey(candidate.resolution);
            if (!seen.contains(key)) {
                seen.insert(key);
                keys.append(key);
            }
        }

        for (const QString &key : keys) {
            const QSize resolution = keyResolution(key);
            m_resolution->addItem(
                VideoDevicePropertiesService::resolutionText(resolution), key);
        }

        const int index = m_resolution->findData(resolutionKey(target.resolution));
        m_resolution->setCurrentIndex(index >= 0 ? index : 0);
    }

    rebuildPixels();

    {
        const QSignalBlocker blocker(m_pixelFormat);
        const int index = m_pixelFormat->findData(target.pixelFormatName);
        if (index >= 0)
            m_pixelFormat->setCurrentIndex(index);
    }

    rebuildFps();

    {
        const QSignalBlocker blocker(m_fps);
        bool selectedNumeric = false;
        for (int item = 0; item < m_fps->count(); ++item) {
            if (m_fps->itemData(item, Qt::UserRole + 1).toString() == target.key()) {
                m_fps->setCurrentIndex(item);
                selectedNumeric = true;
                break;
            }
        }

        // Como OBS: si el formato actual coincide con la salida, se muestra
        // "Emparejar con los FPS de salida" en lugar de un valor duplicado.
        if (selectedNumeric
            && qAbs(target.maxFrameRate - static_cast<float>(m_outputFps)) < 0.6f) {
            m_fps->setCurrentIndex(0);
        }
    }

    m_currentFormat = target;
    m_updating = false;
    updateSummary();
}

VideoFormatInfo VideoDevicePropertiesDialog::selectedFormat() const
{
    if (!m_fps || m_fps->currentIndex() < 0)
        return VideoFormatInfo();

    const int data = m_fps->currentData().toInt();
    if (data >= 0) {
        if (data >= m_formats.size())
            return VideoFormatInfo();
        return m_formats.at(data);
    }

    const QSize resolution = keyResolution(m_resolution->currentData().toString());
    const QString pixel = m_pixelFormat->currentData().toString();

    VideoFormatInfo best;
    bool found = false;

    for (const VideoFormatInfo &format : m_formats) {
        if (format.resolution != resolution)
            continue;
        if (!pixel.isEmpty() && format.pixelFormatName != pixel)
            continue;

        if (!found) {
            best = format;
            found = true;
            continue;
        }

        if (data == -2) {
            if (format.maxFrameRate > best.maxFrameRate)
                best = format;
        } else if (data == -1) {
            const float candidateDistance =
                qAbs(format.maxFrameRate - static_cast<float>(m_outputFps));
            const float bestDistance =
                qAbs(best.maxFrameRate - static_cast<float>(m_outputFps));
            if (candidateDistance < bestDistance
                || (qFuzzyCompare(candidateDistance + 1.0f, bestDistance + 1.0f)
                    && format.maxFrameRate > best.maxFrameRate)) {
                best = format;
            }
        }
    }

    return found ? best : VideoFormatInfo();
}

bool VideoDevicePropertiesDialog::applySelection()
{
    if (m_recording) {
        setStatus(tr("Detén la grabación antes de cambiar el formato."), true);
        return false;
    }

    if (!m_applyHandler) {
        setStatus(tr("No hay un gestor de captura disponible."), true);
        return false;
    }

    const VideoFormatInfo format = selectedFormat();
    if (!format.isValid()) {
        setStatus(tr("No hay un formato válido seleccionado."), true);
        return false;
    }

    const QString devicePath = currentDevicePath();
    setStatus(tr("Aplicando formato…"), false);
    m_applyButton->setEnabled(false);
    m_okButton->setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);

    QString error;
    const bool applied = m_applyHandler(devicePath, format, &error);

    QApplication::restoreOverrideCursor();
    m_applyButton->setEnabled(true);
    m_okButton->setEnabled(true);

    if (!applied) {
        setStatus(error.isEmpty() ? tr("No se pudo aplicar el formato.") : error, true);
        return false;
    }

    m_currentFormat = format;
    m_initialFormat = format;
    updateSummary();
    refreshControlsButton();
    setStatus(tr("Formato aplicado. La cámara ha confirmado el cambio."), false);
    return true;
}

void VideoDevicePropertiesDialog::openControlsDialog()
{
    if (!m_controlsProvider || !m_controlApplyHandler) {
        setStatus(tr("No hay controles de imagen disponibles."), true);
        return;
    }

    const QList<VideoControlInfo> controls = m_controlsProvider(m_devicePath);
    if (controls.isEmpty()) {
        setStatus(tr("Esta cámara no expone controles DirectShow."), true);
        return;
    }

    VideoDeviceControlsDialog dialog(
        m_device.name, controls, m_recording,
        [this](const QString &controlId, int value, bool automatic,
               QString *error) {
            return m_controlApplyHandler(m_devicePath, controlId, value,
                                         automatic, error);
        },
        this);
    dialog.exec();
}

void VideoDevicePropertiesDialog::refreshControlsButton()
{
    if (!m_controlsButton)
        return;

    const bool hasControls = !m_recording && m_controlsProvider
        && m_controlApplyHandler
        && !m_controlsProvider(m_devicePath).isEmpty();

    m_controlsButton->setEnabled(hasControls);
    m_controlsButton->setToolTip(
        hasControls
            ? tr("Abrir el formulario de controles de imagen")
            : tr("Los controles de imagen requieren DirectShow y una cámara activa"));
}
void VideoDevicePropertiesDialog::updateSummary()
{
    const VideoFormatInfo format = selectedFormat();
    if (!format.isValid()) {
        m_summary->setText(tr("Sin selección."));
        if (m_relationship)
            m_relationship->clear();
        return;
    }

    m_summary->setText(
        tr("%1 · %2 · %3")
            .arg(VideoDevicePropertiesService::resolutionText(format.resolution))
            .arg(format.pixelFormatName)
            .arg(format.fpsText()));

    if (!m_relationship)
        return;

    const RecordingConfig recording =
        SettingsManager::instance().config().recording;
    const VideoOutputPlan plan = VideoConfigurationService::plan(
        format, recording,
        m_canvasSize.isValid() ? m_canvasSize : format.resolution);

    QString text = plan.outputText + QLatin1Char('\n') + plan.statusText;
    if (!plan.warningText.isEmpty())
        text += QLatin1Char('\n') + plan.warningText;
    m_relationship->setText(text);
    m_relationship->setStyleSheet(
        plan.matches ? QStringLiteral("color: #9ec79f;")
                     : QStringLiteral("color: #d6b36a;"));
}

void VideoDevicePropertiesDialog::setStatus(const QString &text, bool error)
{
    m_status->setText(text);
    m_status->setStyleSheet(error
                               ? QStringLiteral("color: #e6a0a0;")
                               : QStringLiteral("color: #80a4ae;"));
}
