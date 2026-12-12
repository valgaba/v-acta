#include "widgets/recordingpanel.h"
#include "widgets/button.h"
#include "widgets/vumeter.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QSignalBlocker>
#include <QSize>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

RecordingPanel::RecordingPanel(QWidget *parent) : Panel(tr("Grabación"), parent)
{
    setMinimumHeight(64);
    bodyLayout()->setContentsMargins(0, 0, 0, 0);
    bodyLayout()->setSpacing(0);

    auto *bar = new QWidget(this);
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(6, 3, 6, 3);
    row->setSpacing(4);

    m_record = new Button(bar);
    m_record->setObjectName(QStringLiteral("RecordButton"));
    setRecordIcon(QStringLiteral("rec.svg"));
    m_record->setIconSize(QSize(18, 18));
    m_record->setFixedSize(36, 26);
    m_record->setToolTip(tr("Iniciar grabación"));
    m_record->setAccessibleName(m_record->toolTip());
    row->addWidget(m_record);

    m_pause = new Button(bar);
    m_pause->setObjectName(QStringLiteral("PauseButton"));
    m_pause->SetIcon(QStringLiteral("Pause.svg"));
    m_pause->setIconSize(QSize(14, 14));
    m_pause->setFixedSize(30, 24);
    m_pause->setToolTip(tr("Pausar grabación"));
    m_pause->setAccessibleName(m_pause->toolTip());
    row->addWidget(m_pause);

    m_stop = new Button(bar);
    m_stop->setObjectName(QStringLiteral("StopButton"));
    m_stop->SetIcon(QStringLiteral("Stop.svg"));
    m_stop->setIconSize(QSize(18, 18));
    m_stop->setFixedSize(34, 26);
    m_stop->setToolTip(tr("Detener grabación"));
    m_stop->setAccessibleName(m_stop->toolTip());
    row->addWidget(m_stop);

    m_time = new QLabel(QStringLiteral("00:00:00"), bar);
    m_time->setObjectName(QStringLiteral("RecordingTime"));
    m_time->setMinimumWidth(84);
    row->addWidget(m_time);

    m_state = new QLabel(tr("Sin captura"), bar);
    m_state->setObjectName(QStringLiteral("RecordingState"));
    row->addWidget(m_state);

    // El volumen queda justo debajo del vumetro y con su misma anchura, de modo
    // que ambos elementos se leen como una unidad.
    auto *audioBox = new QWidget(bar);
    auto *audioLayout = new QVBoxLayout(audioBox);
    audioLayout->setContentsMargins(0, 0, 0, 0);
    audioLayout->setSpacing(2);

    m_vuMeter = new VuMeter(audioBox);
    m_vuMeter->setFixedWidth(140);
    m_vuMeter->setDecibelScale(true);
    m_vuMeter->setToolTip(tr("Nivel de audio de la grabación"));
    audioLayout->addWidget(m_vuMeter, 0, Qt::AlignLeft);

    m_volume = new QSlider(Qt::Horizontal, audioBox);
    m_volume->setObjectName(QStringLiteral("RecordingVolume"));
    m_volume->setRange(0, 100);
    m_volume->setSingleStep(1);
    m_volume->setPageStep(10);
    m_volume->setFixedWidth(140);
    m_volume->setFixedHeight(18);
    m_volume->setToolTip(tr("Volumen de entrada de audio"));
    m_volume->setAccessibleName(tr("Volumen de entrada de audio"));
    audioLayout->addWidget(m_volume, 0, Qt::AlignLeft);

    row->addWidget(audioBox);

    m_device = new QLabel(tr("Dispositivo: —"), bar);
    m_device->setObjectName(QStringLiteral("RecordingInfo"));
    m_device->setMaximumWidth(190);
    row->addWidget(m_device);

    m_resolution = new QLabel(tr("Resolución: —"), bar);
    m_resolution->setObjectName(QStringLiteral("RecordingInfo"));
    row->addWidget(m_resolution);

    m_fps = new QLabel(tr("FPS: —"), bar);
    m_fps->setObjectName(QStringLiteral("RecordingInfo"));
    row->addWidget(m_fps);

    m_quality = new QLabel(tr("Calidad: —"), bar);
    m_quality->setObjectName(QStringLiteral("RecordingInfo"));
    row->addWidget(m_quality);

    row->addStretch(1);

    m_storageTime = new QLabel(tr("ALMACENAMIENTO: —"), bar);
    m_storageTime->setObjectName(QStringLiteral("StorageTime"));
    m_storageTime->setToolTip(tr("Espacio libre y tiempo estimado de grabación"));
    row->addWidget(m_storageTime);

    m_cpu = new QLabel(tr("CPU: —"), bar);
    m_cpu->setObjectName(QStringLiteral("StorageCpu"));
    m_cpu->setToolTip(tr("Uso total de CPU del sistema"));
    row->addWidget(m_cpu);

    bodyLayout()->addWidget(bar);

    connect(m_record, &Button::clicked, this, &RecordingPanel::recordRequested);
    connect(m_pause, &Button::clicked, this, &RecordingPanel::pauseRequested);
    connect(m_stop, &Button::clicked, this, &RecordingPanel::stopRequested);

    connect(m_volume, &QSlider::valueChanged, this, [this](int value) {
        m_volume->setToolTip(tr("Volumen de entrada de audio: %1 %").arg(value));
        emit audioVolumeChanged(value);
    });

    m_blinkTimer = new QTimer(this);
    m_blinkTimer->setInterval(500);
    connect(m_blinkTimer, &QTimer::timeout, this, [this]() {
        m_blinkOn = !m_blinkOn;
        setRecordIcon(m_blinkOn ? QStringLiteral("rec.svg")
                                : QStringLiteral("rec-blink.svg"));
    });

    updateControls();
}

void RecordingPanel::setRecordIcon(const QString &name)
{
    const QIcon source(QStringLiteral(":/icons/%1").arg(name));
    const QPixmap pixmap = source.pixmap(20, 20);

    QIcon icon;
    icon.addPixmap(pixmap, QIcon::Normal);
    icon.addPixmap(pixmap, QIcon::Disabled);
    icon.addPixmap(pixmap, QIcon::Active);
    icon.addPixmap(pixmap, QIcon::Selected);

    m_record->setIcon(icon);
}

RecordingPanel::~RecordingPanel() = default;

void RecordingPanel::setCaptureAvailable(bool available)
{
    m_captureAvailable = available;
    updateControls();
}

void RecordingPanel::setRecording(bool recording)
{
    m_recording = recording;
    m_state->setText(recording ? tr("Grabando") : tr("Detenido"));
    m_pause->SetIcon(QStringLiteral("Pause.svg"));
    m_pause->setToolTip(tr("Pausar grabación"));
    m_pause->setAccessibleName(m_pause->toolTip());

    m_record->setToolTip(recording ? tr("Grabando") : tr("Iniciar grabación"));
    m_record->setAccessibleName(m_record->toolTip());

    if (recording) {
        m_blinkOn = true;
        setRecordIcon(QStringLiteral("rec.svg"));
        m_blinkTimer->start();
    } else {
        m_blinkTimer->stop();
        m_blinkOn = true;
        setRecordIcon(QStringLiteral("rec.svg"));
    }

    updateControls();
}

void RecordingPanel::setPaused(bool paused)
{
    m_state->setText(paused ? tr("En pausa")
                            : (m_recording ? tr("Grabando") : tr("Detenido")));
    m_pause->SetIcon(paused ? QStringLiteral("Play.svg")
                            : QStringLiteral("Pause.svg"));
    m_pause->setToolTip(paused ? tr("Reanudar grabación")
                               : tr("Pausar grabación"));
    m_pause->setAccessibleName(m_pause->toolTip());

    if (m_recording) {
        m_record->setToolTip(paused ? tr("Grabación en pausa")
                                    : tr("Grabando"));
        m_record->setAccessibleName(m_record->toolTip());

        if (paused) {
            m_blinkTimer->stop();
            setRecordIcon(QStringLiteral("rec-blink.svg"));
        } else {
            m_blinkOn = true;
            setRecordIcon(QStringLiteral("rec.svg"));
            m_blinkTimer->start();
        }
    }
}

void RecordingPanel::setElapsed(qint64 milliseconds)
{
    if (milliseconds < 0)
        milliseconds = 0;

    const qint64 totalSeconds = milliseconds / 1000;
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds / 60) % 60;
    const qint64 seconds = totalSeconds % 60;

    m_time->setText(QStringLiteral("%1:%2:%3")
                        .arg(hours, 2, 10, QLatin1Char('0'))
                        .arg(minutes, 2, 10, QLatin1Char('0'))
                        .arg(seconds, 2, 10, QLatin1Char('0')));
}

void RecordingPanel::setDeviceName(const QString &name)
{
    m_device->setText(tr("Dispositivo: %1")
                          .arg(name.isEmpty() ? QStringLiteral("—") : name));
    m_device->setToolTip(name);
}

void RecordingPanel::setResolution(const QString &resolution)
{
    m_resolution->setText(resolution.isEmpty() ? QStringLiteral("—")
                                               : resolution);
    m_resolution->setToolTip(tr("Resolución de salida"));
}

void RecordingPanel::setFps(int fps)
{
    m_fps->setText(fps > 0 ? QStringLiteral("%1 FPS").arg(fps)
                           : QStringLiteral("—"));
    m_fps->setToolTip(tr("FPS de salida"));
}

void RecordingPanel::setStateText(const QString &text)
{
    m_state->setText(text);
}

void RecordingPanel::setQuality(const QString &quality)
{
    if (!m_quality)
        return;

    QString label = quality;
    if (quality == QLatin1String("alta"))
        label = tr("Alta");
    else if (quality == QLatin1String("media"))
        label = tr("Media");
    else if (quality == QLatin1String("baja"))
        label = tr("Baja");

    m_quality->setText(tr("Calidad: %1")
                           .arg(label.isEmpty() ? QStringLiteral("—") : label));
}

void RecordingPanel::setStorageInfo(const StorageInfo &info)
{
    if (!m_storageTime)
        return;

    if (!info.valid) {
        m_storageTime->setText(tr("ALMACENAMIENTO: —"));
        m_storageTime->setStyleSheet(QStringLiteral("color: #e6a0a0;"));
        m_storageTime->setToolTip(info.message);
        return;
    }

    const auto formatBytes = [](quint64 bytes) -> QString {
        const double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
        if (gb >= 1024.0)
            return QStringLiteral("%1 TB").arg(gb / 1024.0, 0, 'f', 1);
        if (gb >= 1.0)
            return QStringLiteral("%1 GB").arg(gb, 0, 'f', 1);
        const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
        return QStringLiteral("%1 MB").arg(mb, 0, 'f', 0);
    };

    const auto formatDuration = [](qint64 seconds) -> QString {
        if (seconds <= 0)
            return QStringLiteral("0 min");
        const qint64 hours = seconds / 3600;
        const qint64 minutes = (seconds % 3600) / 60;
        if (hours >= 10)
            return QStringLiteral("%1 h").arg(hours);
        if (hours > 0)
            return QStringLiteral("%1 h %2 min").arg(hours).arg(minutes);
        if (minutes > 0)
            return QStringLiteral("%1 min").arg(minutes);
        return QStringLiteral("%1 s").arg(seconds);
    };

    QString text = tr("ALMACENAMIENTO: %1 · ≈ %2")
                       .arg(formatBytes(info.freeBytes),
                            formatDuration(info.secondsRemaining));
    if (info.measured)
        text += tr(" (actual)");
    m_storageTime->setText(text);

    QString color = QStringLiteral("#9ec79f");
    if (info.state == StorageState::Warning)
        color = QStringLiteral("#d6b36a");
    else if (info.state == StorageState::Critical
             || info.state == StorageState::Error)
        color = QStringLiteral("#e6a0a0");
    m_storageTime->setStyleSheet(QStringLiteral("color: %1;").arg(color));
    m_storageTime->setToolTip(info.message);
}

void RecordingPanel::setCpuUsage(double percent)
{
    if (!m_cpu)
        return;

    if (percent < 0.0) {
        m_cpu->setText(tr("CPU: —"));
        return;
    }

    m_cpu->setText(tr("CPU: %1 %").arg(qRound(percent)));
}

void RecordingPanel::setLevels(float leftDb, float rightDb)
{
    if (m_vuMeter)
        m_vuMeter->setLevels(leftDb, rightDb);
}

void RecordingPanel::resetLevels()
{
    if (m_vuMeter)
        m_vuMeter->reset();
}

void RecordingPanel::updateControls()
{
    m_record->setEnabled(m_captureAvailable && !m_recording);
    m_pause->setEnabled(m_recording);
    m_stop->setEnabled(m_recording);
}

void RecordingPanel::setAudioVolume(int volume)
{
    if (!m_volume)
        return;

    const QSignalBlocker blocker(m_volume);
    m_volume->setValue(qBound(0, volume, 100));
    m_volume->setToolTip(tr("Volumen de entrada de audio: %1 %").arg(m_volume->value()));
}
