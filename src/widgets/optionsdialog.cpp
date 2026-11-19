#include "widgets/optionsdialog.h"
#include "widgets/button.h"
#include "capture/videoconfigurationservice.h"

#include <QAudioDevice>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMediaDevices>
#include <QMessageBox>
#include <QScrollArea>
#include <QSet>
#include <QSize>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

OptionsDialog::OptionsDialog(QWidget *parent, const VideoFormatInfo &inputFormat,
                             const QSize &canvasSize)
    : DialogFrame(tr("Opciones"), parent),
      m_inputFormat(inputFormat),
      m_canvasSize(canvasSize)
{
    setObjectName(QStringLiteral("OptionsDialog"));
    resize(620, 700);

    auto *scroll = new QScrollArea(contentWidget());
    scroll->setObjectName(QStringLiteral("OptionsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *formHost = new QWidget;
    formHost->setObjectName(QStringLiteral("OptionsForm"));
    auto *formLayout = new QVBoxLayout(formHost);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(8);

    // -------------------------------------------------------------------------
    // Audio
    // -------------------------------------------------------------------------
    QVBoxLayout *audioLayout = nullptr;
    QWidget *audioSection = createSection(tr("Audio"), &audioLayout);

    auto *audioForm = new QFormLayout;
    audioForm->setHorizontalSpacing(12);
    audioForm->setVerticalSpacing(8);
    audioForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    m_audioSource = new QComboBox(audioSection);
    m_audioSource->setObjectName(QStringLiteral("Combo"));
    m_audioSource->setMinimumWidth(260);
    audioForm->addRow(tr("Fuente de audio"), m_audioSource);

    m_sampleRate = new QComboBox(audioSection);
    m_sampleRate->setObjectName(QStringLiteral("Combo"));
    m_sampleRate->addItem(QStringLiteral("44.100 Hz"), 44100);
    m_sampleRate->addItem(QStringLiteral("48.000 Hz"), 48000);
    audioForm->addRow(tr("Frecuencia"), m_sampleRate);

    m_channels = new QComboBox(audioSection);
    m_channels->setObjectName(QStringLiteral("Combo"));
    m_channels->addItem(tr("Mono"), 1);
    m_channels->addItem(tr("Estéreo"), 2);
    audioForm->addRow(tr("Canales"), m_channels);

    auto *volumeRow = new QWidget(audioSection);
    auto *volumeLayout = new QHBoxLayout(volumeRow);
    volumeLayout->setContentsMargins(0, 0, 0, 0);
    volumeLayout->setSpacing(8);

    m_volume = new QSlider(Qt::Horizontal, volumeRow);
    m_volume->setRange(0, 100);
    m_volume->setSingleStep(1);
    m_volume->setPageStep(10);
    m_volume->setMinimumWidth(160);

    m_volumeValue = new QLabel(QStringLiteral("100 %"), volumeRow);
    m_volumeValue->setObjectName(QStringLiteral("VolumeValue"));
    m_volumeValue->setFixedWidth(46);
    m_volumeValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    volumeLayout->addWidget(m_volume, 1);
    volumeLayout->addWidget(m_volumeValue);
    audioForm->addRow(tr("Volumen de entrada"), volumeRow);

    m_offset = new QSpinBox(audioSection);
    m_offset->setRange(-1000, 1000);
    m_offset->setSingleStep(10);
    m_offset->setSuffix(QStringLiteral(" ms"));
    audioForm->addRow(tr("Desfase de audio"), m_offset);

    audioLayout->addLayout(audioForm);
    formLayout->addWidget(audioSection);

    // -------------------------------------------------------------------------
    // Camara (entrada)
    // -------------------------------------------------------------------------
    QVBoxLayout *inputLayout = nullptr;
    QWidget *inputSection = createSection(tr("Cámara (entrada)"), &inputLayout);

    m_inputSummary = new QLabel(inputSection);
    m_inputSummary->setObjectName(QStringLiteral("VideoInputSummary"));
    m_inputSummary->setWordWrap(true);
    inputLayout->addWidget(m_inputSummary);

    m_inputDetails = new QLabel(inputSection);
    m_inputDetails->setObjectName(QStringLiteral("SectionHint"));
    m_inputDetails->setWordWrap(true);
    inputLayout->addWidget(m_inputDetails);

    auto *inputHint = new QLabel(
        tr("La resolución, los FPS y el formato de entrada se cambian en "
           "Propiedades de la cámara. Aquí solo se muestra el formato efectivo."),
        inputSection);
    inputHint->setObjectName(QStringLiteral("SectionHint"));
    inputHint->setWordWrap(true);
    inputLayout->addWidget(inputHint);
    formLayout->addWidget(inputSection);

    // -------------------------------------------------------------------------
    // Grabacion
    // -------------------------------------------------------------------------
    QVBoxLayout *recordingLayout = nullptr;
    QWidget *recordingSection = createSection(tr("Grabación (salida)"),
                                              &recordingLayout);

    auto *recordingForm = new QFormLayout;
    recordingForm->setHorizontalSpacing(12);
    recordingForm->setVerticalSpacing(8);
    recordingForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    m_format = new QComboBox(recordingSection);
    m_format->setObjectName(QStringLiteral("Combo"));
    m_format->addItem(QStringLiteral("MP4"), QStringLiteral("mp4"));
    m_format->addItem(QStringLiteral("MOV"), QStringLiteral("mov"));
    m_format->addItem(QStringLiteral("MKV"), QStringLiteral("mkv"));
    m_format->addItem(QStringLiteral("AVI"), QStringLiteral("avi"));
    recordingForm->addRow(tr("Formato"), m_format);

    m_codec = new QComboBox(recordingSection);
    m_codec->setObjectName(QStringLiteral("Combo"));
    recordingForm->addRow(tr("Códec de vídeo"), m_codec);

    m_quality = new QComboBox(recordingSection);
    m_quality->setObjectName(QStringLiteral("Combo"));
    m_quality->addItem(tr("Alta"), QStringLiteral("alta"));
    m_quality->addItem(tr("Media"), QStringLiteral("media"));
    m_quality->addItem(tr("Baja"), QStringLiteral("baja"));
    recordingForm->addRow(tr("Calidad"), m_quality);

    m_qualityHint = new QLabel(recordingSection);
    m_qualityHint->setObjectName(QStringLiteral("SectionHint"));
    m_qualityHint->setWordWrap(true);
    recordingForm->addRow(m_qualityHint);

    m_resolution = new QComboBox(recordingSection);
    m_resolution->setObjectName(QStringLiteral("Combo"));
    recordingForm->addRow(tr("Resolución de salida"), m_resolution);

    m_fps = new QComboBox(recordingSection);
    m_fps->setObjectName(QStringLiteral("Combo"));
    recordingForm->addRow(tr("FPS de salida"), m_fps);

    m_relationship = new QLabel(recordingSection);
    m_relationship->setObjectName(QStringLiteral("VideoRelationship"));
    m_relationship->setWordWrap(true);
    recordingForm->addRow(m_relationship);

    auto *recommendRow = new QHBoxLayout;
    recommendRow->setContentsMargins(0, 0, 0, 0);
    m_recommended = new Button(recordingSection);
    m_recommended->setText(tr("Configuración recomendada"));
    m_recommended->setFixedHeight(26);
    m_recommended->setToolTip(
        tr("Usa la resolución y los FPS de entrada, calidad alta y H.264. "
           "No cambia el formato de la cámara."));
    recommendRow->addWidget(m_recommended);
    recommendRow->addStretch(1);
    recordingForm->addRow(recommendRow);

    auto *directoryRow = new QWidget(recordingSection);
    auto *directoryLayout = new QHBoxLayout(directoryRow);
    directoryLayout->setContentsMargins(0, 0, 0, 0);
    directoryLayout->setSpacing(8);

    m_directory = new QLineEdit(directoryRow);
    m_directory->setObjectName(QStringLiteral("DirectoryEdit"));
    m_directory->setCursorPosition(0);

    auto *browse = new Button(directoryRow);
    browse->SetIcon(QStringLiteral("folder.svg"));
    browse->setFixedSize(28, 24);
    browse->setIconSize(QSize(18, 18));
    browse->setToolTip(tr("Elegir carpeta"));
    browse->setAccessibleName(browse->toolTip());

    directoryLayout->addWidget(m_directory, 1);
    directoryLayout->addWidget(browse);
    recordingForm->addRow(tr("Carpeta de destino"), directoryRow);

    m_prefix = new QLineEdit(recordingSection);
    m_prefix->setPlaceholderText(QStringLiteral("V-ACTA"));
    recordingForm->addRow(tr("Prefijo del archivo"), m_prefix);

    recordingLayout->addLayout(recordingForm);
    formLayout->addWidget(recordingSection);

    formLayout->addStretch(1);
    scroll->setWidget(formHost);
    contentLayout()->addWidget(scroll, 1);

    // -------------------------------------------------------------------------
    // Botonera
    // -------------------------------------------------------------------------
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);

    auto *cancel = new Button(this);
    cancel->setText(tr("Cancelar"));
    cancel->setFixedSize(86, 26);

    auto *save = new Button(this);
    save->setText(tr("Guardar"));
    save->setObjectName(QStringLiteral("SaveOptions"));
    save->setFixedSize(86, 26);

    buttons->addWidget(cancel);
    buttons->addWidget(save);
    contentLayout()->addLayout(buttons);

    connect(cancel, &Button::clicked, this, &QWidget::close);
    connect(save, &Button::clicked, this, [this]() {
        if (saveToSettings())
            accept();
    });
    connect(browse, &Button::clicked, this, [this]() {
        const QString path = QFileDialog::getExistingDirectory(
            this, tr("Carpeta de destino de las grabaciones"), m_directory->text());
        if (!path.isEmpty())
            m_directory->setText(QDir::toNativeSeparators(path));
    });
    connect(m_volume, &QSlider::valueChanged, this, [this](int value) {
        m_volumeValue->setText(QStringLiteral("%1 %").arg(value));
    });
    connect(m_format, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        populateCodecs();
        updateQualityHint();
        updateRelationship();
    });
    connect(m_codec, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                updateQualityHint();
                updateRelationship();
            });
    connect(m_quality, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                updateQualityHint();
                updateRelationship();
            });
    connect(m_resolution, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updateRelationship(); });
    connect(m_fps, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateRelationship(); });
    connect(m_recommended, &Button::clicked, this,
            &OptionsDialog::applyRecommendedOutput);

    loadFromSettings();
}

OptionsDialog::~OptionsDialog() = default;

QWidget *OptionsDialog::createSection(const QString &title, QVBoxLayout **sectionLayout)
{
    auto *section = new QFrame(contentWidget());
    section->setObjectName(QStringLiteral("OptionsSection"));

    auto *layout = new QVBoxLayout(section);
    layout->setContentsMargins(10, 8, 10, 10);
    layout->setSpacing(8);

    auto *titleLabel = new QLabel(title, section);
    titleLabel->setObjectName(QStringLiteral("SectionTitle"));
    layout->addWidget(titleLabel);

    if (sectionLayout)
        *sectionLayout = layout;

    return section;
}

void OptionsDialog::populateAudioDevices()
{
    m_audioSource->clear();
    m_audioSource->addItem(tr("Sin audio"), QString());

    const QList<QAudioDevice> devices = QMediaDevices::audioInputs();
    for (const QAudioDevice &device : devices)
        m_audioSource->addItem(device.description(), QString::fromUtf8(device.id()));

    const int index = m_audioSource->findData(m_config.audio.inputId);
    m_audioSource->setCurrentIndex(index >= 0 ? index : 0);
}

void OptionsDialog::populateResolutionChoices()
{
    const QString previous = m_resolution->currentData().toString();
    m_resolution->clear();
    m_resolution->addItem(tr("Igual que la entrada"), QStringLiteral("input"));
    m_resolution->addItem(tr("Lienzo de composición (heredado)"),
                          QStringLiteral("original"));

    const QList<QSize> sizes = {
        QSize(1920, 1080), QSize(1280, 720), QSize(854, 480)
    };
    QSet<QString> seen;
    seen.insert(QStringLiteral("input"));
    seen.insert(QStringLiteral("original"));

    if (m_inputFormat.resolution.isValid()) {
        const QString key = QStringLiteral("%1x%2")
                                .arg(m_inputFormat.resolution.width())
                                .arg(m_inputFormat.resolution.height());
        if (!seen.contains(key)) {
            seen.insert(key);
            m_resolution->addItem(
                tr("%1 × %2 (entrada)")
                    .arg(m_inputFormat.resolution.width())
                    .arg(m_inputFormat.resolution.height()),
                key);
        }
    }

    for (const QSize &size : sizes) {
        const QString key = QStringLiteral("%1x%2")
                                .arg(size.width())
                                .arg(size.height());
        if (seen.contains(key))
            continue;
        seen.insert(key);
        m_resolution->addItem(
            QStringLiteral("%1 × %2").arg(size.width()).arg(size.height()),
            key);
    }

    int index = m_resolution->findData(previous);
    if (index < 0)
        index = m_resolution->findData(m_config.recording.resolution);
    if (index < 0)
        index = 0;
    m_resolution->setCurrentIndex(index);
}

void OptionsDialog::populateFpsChoices()
{
    const int previous = m_fps->currentData().toInt();
    m_fps->clear();
    m_fps->addItem(tr("Igual que la entrada"), 0);

    const QList<int> rates = {24, 25, 30, 50, 60};
    QSet<int> seen;
    seen.insert(0);
    for (int rate : rates) {
        if (seen.contains(rate))
            continue;
        seen.insert(rate);
        m_fps->addItem(QString::number(rate), rate);
    }

    const int inputFps = m_inputFormat.maxFrameRate > 0.0f
        ? qRound(m_inputFormat.maxFrameRate)
        : 0;
    if (inputFps > 0 && !seen.contains(inputFps)) {
        m_fps->addItem(tr("%1 (entrada)").arg(inputFps), inputFps);
    }

    int index = m_fps->findData(previous);
    if (index < 0)
        index = m_fps->findData(m_config.recording.fps);
    if (index < 0)
        index = 0;
    m_fps->setCurrentIndex(index);
}

void OptionsDialog::updateInputSummary()
{
    if (!m_inputFormat.isValid() || !m_inputFormat.resolution.isValid()) {
        m_inputSummary->setText(
            tr("No hay una cámara activa con formato confirmado."));
        m_inputDetails->setText(
            tr("Selecciona una cámara y aplica un formato en sus Propiedades."));
        return;
    }

    const int fps = qRound(m_inputFormat.maxFrameRate);
    m_inputSummary->setText(
        tr("Entrada de cámara: %1 × %2 — %3 FPS")
            .arg(m_inputFormat.resolution.width())
            .arg(m_inputFormat.resolution.height())
            .arg(fps));
    m_inputDetails->setText(
        tr("Formato de píxel: %1\n"
           "Espacio de color y rango: no expuesto por el backend de captura.")
            .arg(m_inputFormat.pixelFormatName.isEmpty()
                     ? tr("no expuesto")
                     : m_inputFormat.pixelFormatName));
}

void OptionsDialog::updateRelationship()
{
    RecordingConfig recording = m_config.recording;
    recording.resolution = m_resolution->currentData().toString();
    recording.fps = m_fps->currentData().toInt();
    recording.codec = m_codec->currentData().toString();
    recording.quality = m_quality->currentData().toString();

    const QSize canvas = m_canvasSize.isValid()
        ? m_canvasSize
        : (m_inputFormat.resolution.isValid() ? m_inputFormat.resolution
                                              : QSize(1920, 1080));
    const VideoOutputPlan plan = VideoConfigurationService::plan(
        m_inputFormat, recording, canvas);

    QString text = plan.entryText + QLatin1Char('\n') + plan.outputText
        + QLatin1Char('\n') + plan.statusText;
    if (!plan.warningText.isEmpty())
        text += QLatin1Char('\n') + plan.warningText;

    m_relationship->setText(text);
    m_relationship->setStyleSheet(
        plan.matches ? QStringLiteral("color: #9ec79f;")
                     : QStringLiteral("color: #d6b36a;"));
}

void OptionsDialog::updateQualityHint()
{
    m_qualityHint->setText(VideoConfigurationService::qualityDescription(
        m_codec->currentData().toString(),
        m_quality->currentData().toString()));
}

void OptionsDialog::applyRecommendedOutput()
{
    const int inputIndex = m_resolution->findData(QStringLiteral("input"));
    if (inputIndex >= 0)
        m_resolution->setCurrentIndex(inputIndex);

    const int inputFpsIndex = m_fps->findData(0);
    if (inputFpsIndex >= 0)
        m_fps->setCurrentIndex(inputFpsIndex);

    const int highIndex = m_quality->findData(QStringLiteral("alta"));
    if (highIndex >= 0)
        m_quality->setCurrentIndex(highIndex);

    const int h264Index = m_codec->findData(QStringLiteral("h264"));
    if (h264Index >= 0)
        m_codec->setCurrentIndex(h264Index);

    updateQualityHint();
    updateRelationship();
}

void OptionsDialog::populateCodecs()
{
    const QString format = m_format->currentData().toString();
    const QString previous = m_codec->currentData().toString();

    m_codec->clear();
    if (format == QLatin1String("avi")) {
        m_codec->addItem(QStringLiteral("MPEG-4"), QStringLiteral("mpeg4"));
    } else {
        m_codec->addItem(QStringLiteral("H.264 / AVC"), QStringLiteral("h264"));
        m_codec->addItem(QStringLiteral("H.265 / HEVC"), QStringLiteral("h265"));
    }

    int index = m_codec->findData(previous);
    if (index < 0)
        index = m_codec->findData(m_config.recording.codec);
    m_codec->setCurrentIndex(index >= 0 ? index : 0);
}

void OptionsDialog::loadFromSettings()
{
    m_config = SettingsManager::instance().config();

    if (!m_inputFormat.isValid()) {
        m_inputFormat = VideoConfigurationService::savedInputFormat(
            m_config.video.deviceId);
    }
    if (!m_inputFormat.isValid()) {
        m_inputFormat.resolution = QSize(1920, 1080);
        m_inputFormat.minFrameRate = 30.0f;
        m_inputFormat.maxFrameRate = 30.0f;
    }

    populateAudioDevices();
    m_sampleRate->setCurrentIndex(m_sampleRate->findData(m_config.audio.sampleRate));
    m_channels->setCurrentIndex(m_channels->findData(m_config.audio.channels));
    m_volume->setValue(m_config.audio.volume);
    m_volumeValue->setText(QStringLiteral("%1 %").arg(m_config.audio.volume));
    m_offset->setValue(m_config.audio.offsetMs);

    const int formatIndex = m_format->findData(m_config.recording.format);
    m_format->setCurrentIndex(formatIndex >= 0 ? formatIndex : 0);
    populateCodecs();

    const int qualityIndex = m_quality->findData(m_config.recording.quality);
    m_quality->setCurrentIndex(qualityIndex >= 0 ? qualityIndex : 0);

    populateResolutionChoices();
    populateFpsChoices();

    const int resolutionIndex = m_resolution->findData(m_config.recording.resolution);
    m_resolution->setCurrentIndex(resolutionIndex >= 0 ? resolutionIndex : 0);

    const int fpsIndex = m_fps->findData(m_config.recording.fps);
    m_fps->setCurrentIndex(fpsIndex >= 0 ? fpsIndex : 0);

    m_directory->setText(QDir::toNativeSeparators(m_config.recording.directory));
    m_prefix->setText(m_config.recording.fileNamePrefix);

    updateInputSummary();
    updateQualityHint();
    updateRelationship();
}

bool OptionsDialog::saveToSettings()
{
    const QString directory = QDir::fromNativeSeparators(m_directory->text().trimmed());
    if (directory.isEmpty()) {
        QMessageBox::warning(this, tr("Opciones"),
                             tr("Elige una carpeta de destino para las grabaciones."));
        return false;
    }

    if (!QFileInfo(directory).isDir() && !QDir().mkpath(directory)) {
        QMessageBox::warning(this, tr("Opciones"),
                             tr("No se pudo crear la carpeta de destino:\n%1").arg(directory));
        return false;
    }

    QString prefix = m_prefix->text().trimmed();
    if (prefix.isEmpty())
        prefix = QStringLiteral("V-ACTA");

    m_config.audio.inputId = m_audioSource->currentData().toString();
    m_config.audio.inputName = m_audioSource->currentIndex() > 0
        ? m_audioSource->currentText() : QString();
    m_config.audio.sampleRate = m_sampleRate->currentData().toInt();
    m_config.audio.channels = m_channels->currentData().toInt();
    m_config.audio.volume = m_volume->value();
    m_config.audio.offsetMs = m_offset->value();

    m_config.recording.format = m_format->currentData().toString();
    m_config.recording.codec = m_codec->currentData().toString();
    m_config.recording.quality = m_quality->currentData().toString();
    m_config.recording.resolution = m_resolution->currentData().toString();
    m_config.recording.fps = m_fps->currentData().toInt();
    m_config.recording.directory = directory;
    m_config.recording.fileNamePrefix = prefix;

    SettingsManager::instance().config() = m_config;

    QString error;
    if (!SettingsManager::instance().save(&error)) {
        QMessageBox::warning(this, tr("Opciones"),
                             tr("No se pudo guardar la configuración:\n%1").arg(error));
        return false;
    }

    return true;
}
