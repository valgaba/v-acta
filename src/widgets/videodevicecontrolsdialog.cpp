#include "widgets/videodevicecontrolsdialog.h"

#include "widgets/button.h"

#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

#include <utility>

VideoDeviceControlsDialog::VideoDeviceControlsDialog(
    const QString &deviceName,
    const QList<VideoControlInfo> &controls,
    bool recording,
    ApplyHandler applyHandler,
    QWidget *parent)
    : DialogFrame(tr("Controles de imagen — %1").arg(deviceName), parent),
      m_controls(controls),
      m_recording(recording),
      m_applyHandler(std::move(applyHandler))
{
    setObjectName(QStringLiteral("VideoDeviceControlsDialog"));
    resize(820, 520);

    auto *scroll = new QScrollArea(contentWidget());
    scroll->setObjectName(QStringLiteral("DeviceControlsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *host = new QWidget;
    host->setObjectName(QStringLiteral("DeviceControlsForm"));
    auto *columns = new QHBoxLayout(host);
    columns->setContentsMargins(6, 6, 6, 6);
    columns->setSpacing(14);

    if (m_controls.isEmpty()) {
        auto *hint = new QLabel(
            tr("La cámara no expone controles de imagen DirectShow."), host);
        hint->setObjectName(QStringLiteral("SectionHint"));
        hint->setWordWrap(true);
        columns->addWidget(hint);
    }

    for (const VideoControlInfo &control : m_controls) {
        auto *column = new QWidget(host);
        column->setFixedWidth(112);
        auto *layout = new QVBoxLayout(column);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(5);

        auto *name = new QLabel(control.name, column);
        name->setObjectName(QStringLiteral("SectionHint"));
        name->setWordWrap(true);
        name->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        name->setFixedHeight(38);
        layout->addWidget(name);

        if (control.readOnly) {
            auto *value = new QLabel(QString::number(control.currentValue),
                                      column);
            value->setObjectName(QStringLiteral("ControlValue"));
            value->setAlignment(Qt::AlignCenter);
            layout->addWidget(value);

            auto *readOnly = new QLabel(tr("Solo lectura"), column);
            readOnly->setObjectName(QStringLiteral("SectionHint"));
            readOnly->setAlignment(Qt::AlignCenter);
            layout->addWidget(readOnly);
            layout->addStretch(1);
            columns->addWidget(column, 0, Qt::AlignTop);
            continue;
        }

        auto *slider = new QSlider(Qt::Vertical, column);
        slider->setRange(control.minimum, control.maximum);
        slider->setSingleStep(qMax(1, control.step));
        slider->setPageStep(qMax(1, control.step * 10));
        slider->setValue(control.currentValue);
        slider->setFixedSize(42, 210);
        slider->setEnabled(!m_recording && !control.automatic);

        auto *spin = new QSpinBox(column);
        spin->setRange(control.minimum, control.maximum);
        spin->setSingleStep(qMax(1, control.step));
        spin->setValue(control.currentValue);
        spin->setFixedWidth(86);
        spin->setEnabled(!m_recording && !control.automatic);

        auto *automatic = new QCheckBox(tr("Auto"), column);
        automatic->setChecked(control.automatic);
        automatic->setEnabled(control.autoSupported && !m_recording);

        connect(slider, &QSlider::valueChanged, spin, [spin](int value) {
            const QSignalBlocker blocker(spin);
            spin->setValue(value);
        });
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), slider,
                [slider](int value) {
                    const QSignalBlocker blocker(slider);
                    slider->setValue(value);
                });

        const QString controlId = control.id;
        connect(slider, &QSlider::sliderReleased, this,
                [this, controlId, spin, automatic]() {
                    applyControl(controlId, spin->value(),
                                 automatic->isChecked());
                });
        connect(spin, &QSpinBox::editingFinished, this,
                [this, controlId, spin, automatic]() {
                    applyControl(controlId, spin->value(),
                                 automatic->isChecked());
                });
        connect(automatic, &QCheckBox::toggled, this,
                [this, controlId, spin, slider, automatic](bool checked) {
                    slider->setEnabled(!m_recording && !checked);
                    spin->setEnabled(!m_recording && !checked);
                    applyControl(controlId, spin->value(), checked);
                });

        layout->addWidget(slider, 0, Qt::AlignHCenter);
        layout->addWidget(spin, 0, Qt::AlignHCenter);
        if (control.autoSupported)
            layout->addWidget(automatic, 0, Qt::AlignHCenter);
        layout->addStretch(1);

        columns->addWidget(column, 0, Qt::AlignTop);
    }

    columns->addStretch(1);
    scroll->setWidget(host);
    contentLayout()->addWidget(scroll, 1);

    m_status = new QLabel(tr("Los cambios se aplican directamente a la cámara."),
                          contentWidget());
    m_status->setObjectName(QStringLiteral("SectionHint"));
    m_status->setWordWrap(true);
    contentLayout()->addWidget(m_status);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    m_closeButton = new Button(this);
    m_closeButton->setText(tr("Cerrar"));
    m_closeButton->setObjectName(QStringLiteral("SaveOptions"));
    m_closeButton->setFixedSize(86, 26);
    connect(m_closeButton, &Button::clicked, this, &QWidget::close);
    buttons->addWidget(m_closeButton);
    contentLayout()->addLayout(buttons);

    if (m_recording) {
        m_status->setText(
            tr("Detén la grabación para modificar los controles de imagen."));
        m_status->setStyleSheet(QStringLiteral("color: #e6a0a0;"));
    }
}

VideoDeviceControlsDialog::~VideoDeviceControlsDialog() = default;

void VideoDeviceControlsDialog::applyControl(const QString &controlId,
                                             int value, bool automatic)
{
    if (m_recording) {
        setStatus(tr("Detén la grabación para cambiar los controles."), true);
        return;
    }

    if (!m_applyHandler) {
        setStatus(tr("No hay un gestor de controles disponible."), true);
        return;
    }

    QString error;
    if (!m_applyHandler(controlId, value, automatic, &error)) {
        setStatus(error.isEmpty() ? tr("La cámara rechazó el control.")
                                  : error,
                  true);
        return;
    }

    setStatus(tr("Control de imagen aplicado."), false);
}

void VideoDeviceControlsDialog::setStatus(const QString &text, bool error)
{
    m_status->setText(text);
    m_status->setStyleSheet(error
                               ? QStringLiteral("color: #e6a0a0;")
                               : QStringLiteral("color: #80a4ae;"));
}
