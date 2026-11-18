#include "widgets/recordingpanel.h"
#include "widgets/button.h"
#include "widgets/vumeter.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QSize>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

RecordingPanel::RecordingPanel(QWidget *parent) : Panel(tr("Grabación"), parent)
{
    setMinimumHeight(104);
    bodyLayout()->setContentsMargins(0, 0, 0, 0);
    bodyLayout()->setSpacing(0);

    auto *bar = new QWidget(this);
    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(12, 6, 12, 6);
    layout->setSpacing(10);

    m_record = new Button(bar);
    m_record->setObjectName(QStringLiteral("RecordButton"));
    setRecordIcon(QStringLiteral("rec.svg"));
    m_record->setIconSize(QSize(20, 20));
    m_record->setFixedSize(38, 28);
    m_record->setToolTip(tr("Iniciar grabación"));
    m_record->setAccessibleName(m_record->toolTip());
    layout->addWidget(m_record);

    m_pause = new Button(bar);
    m_pause->setObjectName(QStringLiteral("PauseButton"));
    m_pause->SetIcon(QStringLiteral("Pause.svg"));
    m_pause->setIconSize(QSize(16, 16));
    m_pause->setFixedSize(32, 26);
    m_pause->setToolTip(tr("Pausar grabación"));
    m_pause->setAccessibleName(m_pause->toolTip());
    layout->addWidget(m_pause);

    m_stop = new Button(bar);
    m_stop->setObjectName(QStringLiteral("StopButton"));
    m_stop->SetIcon(QStringLiteral("Stop.svg"));
    m_stop->setIconSize(QSize(20, 20));
    m_stop->setFixedSize(36, 28);
    m_stop->setToolTip(tr("Detener grabación"));
    m_stop->setAccessibleName(m_stop->toolTip());
    layout->addWidget(m_stop);

    m_time = new QLabel(QStringLiteral("00:00:00"), bar);
    m_time->setObjectName(QStringLiteral("RecordingTime"));
    layout->addWidget(m_time);

    m_state = new QLabel(tr("Sin captura"), bar);
    m_state->setObjectName(QStringLiteral("RecordingState"));
    layout->addWidget(m_state);

    m_vuMeter = new VuMeter(bar);
    m_vuMeter->setFixedWidth(150);
    m_vuMeter->setDecibelScale(true);
    m_vuMeter->setToolTip(tr("Nivel de audio de la grabación"));
    layout->addWidget(m_vuMeter);

    layout->addStretch(1);

    const auto addInfo = [this, layout](QLabel **target, const QString &text) {
        auto *label = new QLabel(text, this);
        label->setObjectName(QStringLiteral("RecordingInfo"));
        *target = label;
        layout->addWidget(label);
    };

    addInfo(&m_device, tr("Dispositivo: —"));
    addInfo(&m_resolution, tr("Resolución: —"));
    addInfo(&m_fps, tr("FPS: —"));

    bodyLayout()->addWidget(bar);

    connect(m_record, &Button::clicked, this, &RecordingPanel::recordRequested);
    connect(m_pause, &Button::clicked, this, &RecordingPanel::pauseRequested);
    connect(m_stop, &Button::clicked, this, &RecordingPanel::stopRequested);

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
    m_state->setText(paused ? tr("En pausa") : (m_recording ? tr("Grabando") : tr("Detenido")));
    m_pause->SetIcon(paused ? QStringLiteral("Play.svg") : QStringLiteral("Pause.svg"));
    m_pause->setToolTip(paused ? tr("Reanudar grabación") : tr("Pausar grabación"));
    m_pause->setAccessibleName(m_pause->toolTip());

    if (m_recording) {
        m_record->setToolTip(paused ? tr("Grabación en pausa") : tr("Grabando"));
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
    m_device->setText(tr("Dispositivo: %1").arg(name.isEmpty() ? QStringLiteral("—") : name));
}

void RecordingPanel::setResolution(const QString &resolution)
{
    m_resolution->setText(tr("Resolución: %1").arg(resolution.isEmpty() ? QStringLiteral("—") : resolution));
}

void RecordingPanel::setFps(int fps)
{
    m_fps->setText(tr("FPS: %1").arg(fps > 0 ? QString::number(fps) : QStringLiteral("—")));
}

void RecordingPanel::setStateText(const QString &text)
{
    m_state->setText(text);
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
