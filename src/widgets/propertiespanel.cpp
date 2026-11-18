#include "widgets/propertiespanel.h"
#include "widgets/button.h"

#include "composition/clockoverlayitem.h"
#include "composition/compositionview.h"
#include "composition/imageoverlayitem.h"
#include "composition/overlayitem.h"
#include "composition/textoverlayitem.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QFont>
#include <QFontComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointF>
#include <QRectF>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

namespace {

QLabel *sectionLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("SectionTitle"));
    return label;
}

QLabel *propertyLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("PropertyLabel"));
    label->setFixedWidth(86);
    return label;
}

} // namespace

PropertiesPanel::PropertiesPanel(QWidget *parent) : Panel(tr("Propiedades"), parent)
{
    bodyLayout()->setContentsMargins(0, 0, 0, 0);
    bodyLayout()->setSpacing(0);

    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("PropertiesScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_content = new QWidget;
    m_content->setObjectName(QStringLiteral("PropertiesContent"));
    m_layout = new QVBoxLayout(m_content);
    m_layout->setContentsMargins(8, 6, 8, 6);
    m_layout->setSpacing(5);
    m_layout->setAlignment(Qt::AlignTop);

    m_scroll->setWidget(m_content);
    bodyLayout()->addWidget(m_scroll);

    rebuild();
}

PropertiesPanel::~PropertiesPanel() = default;

void PropertiesPanel::setCompositionView(CompositionView *view)
{
    if (m_view)
        disconnect(m_view, nullptr, this, nullptr);

    m_view = view;
    if (!m_view)
        return;

    connect(m_view, &CompositionView::selectionChanged, this, [this](OverlayItem *) {
        rebuild();
    });
    connect(m_view, &CompositionView::itemGeometryChanged, this, [this](OverlayItem *item) {
        if (item == m_item)
            updateGeometryFields();
    });
    connect(m_view, &CompositionView::itemNameChanged, this, [this](OverlayItem *item) {
        if (item == m_item && m_nameEdit) {
            const QSignalBlocker blocker(m_nameEdit);
            m_nameEdit->setText(item->name());
        }
    });

    rebuild();
}

void PropertiesPanel::clearForm()
{
    m_nameEdit = nullptr;
    m_x = nullptr;
    m_y = nullptr;
    m_w = nullptr;
    m_h = nullptr;
    m_rotation = nullptr;
    m_opacity = nullptr;
    m_opacityValue = nullptr;

    while (QLayoutItem *item = m_layout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
}

void PropertiesPanel::addSection(const QString &title)
{
    m_layout->addWidget(sectionLabel(title));
}

void PropertiesPanel::addRow(const QString &label, QWidget *field)
{
    if (!field)
        return;

    auto *row = new QWidget(m_content);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(propertyLabel(label));
    layout->addWidget(field, 1);
    m_layout->addWidget(row);
}

void PropertiesPanel::addFullRow(QWidget *field)
{
    if (field)
        m_layout->addWidget(field);
}

QWidget *PropertiesPanel::createColorButton(const QColor &color,
                                            const std::function<void(const QColor &)> &onChange)
{
    auto *button = new Button(m_content);
    button->setFixedSize(34, 22);
    button->setText(QString());
    button->setToolTip(tr("Elegir color"));
    button->setProperty("color", color);

    const auto applyStyle = [button](const QColor &value) {
        button->setStyleSheet(QStringLiteral(
            "background-color: rgba(%1,%2,%3,%4); border: 1px solid #686b74;")
            .arg(value.red()).arg(value.green()).arg(value.blue()).arg(value.alpha()));
    };
    applyStyle(color);

    connect(button, &Button::clicked, this,
            [this, button, onChange, applyStyle]() {
                const QColor current = button->property("color").value<QColor>();
                const QColor chosen = QColorDialog::getColor(
                    current, this, tr("Elegir color"), QColorDialog::ShowAlphaChannel);
                if (!chosen.isValid())
                    return;

                button->setProperty("color", chosen);
                applyStyle(chosen);
                onChange(chosen);
            });

    return button;
}

void PropertiesPanel::rebuild()
{
    clearForm();

    m_updating = true;
    m_item = m_view ? m_view->selectedItem() : nullptr;

    if (!m_item) {
        addSection(tr("Propiedades"));
        auto *hint = new QLabel(tr("Selecciona un elemento de la composición"));
        hint->setObjectName(QStringLiteral("Placeholder"));
        hint->setWordWrap(true);
        hint->setAlignment(Qt::AlignCenter);
        addFullRow(hint);
        m_updating = false;
        return;
    }

    OverlayItem *item = m_item;

    addSection(tr("Elemento"));

    m_nameEdit = new QLineEdit(item->name(), m_content);
    addRow(tr("Nombre"), m_nameEdit);
    connect(m_nameEdit, &QLineEdit::textEdited, this, [this, item](const QString &text) {
        if (m_view)
            m_view->renameItem(item, text);
    });

    m_x = new QSpinBox(m_content);
    m_x->setRange(-5000, 5000);
    m_x->setValue(qRound(item->rect().x()));
    addRow(tr("X"), m_x);

    m_y = new QSpinBox(m_content);
    m_y->setRange(-5000, 5000);
    m_y->setValue(qRound(item->rect().y()));
    addRow(tr("Y"), m_y);

    m_w = new QSpinBox(m_content);
    m_w->setRange(1, 5000);
    m_w->setValue(qRound(item->rect().width()));
    addRow(tr("Ancho"), m_w);

    m_h = new QSpinBox(m_content);
    m_h->setRange(1, 5000);
    m_h->setValue(qRound(item->rect().height()));
    addRow(tr("Alto"), m_h);

    m_rotation = new QSpinBox(m_content);
    m_rotation->setRange(-180, 180);
    m_rotation->setSuffix(QStringLiteral(" °"));
    m_rotation->setValue(qRound(item->rotation()));
    addRow(tr("Rotación"), m_rotation);

    auto *opacityRow = new QWidget(m_content);
    auto *opacityLayout = new QHBoxLayout(opacityRow);
    opacityLayout->setContentsMargins(0, 0, 0, 0);
    opacityLayout->setSpacing(6);

    m_opacity = new QSlider(Qt::Horizontal, opacityRow);
    m_opacity->setRange(0, 100);
    m_opacity->setValue(qRound(item->opacity() * 100));
    m_opacityValue = new QLabel(QStringLiteral("%1 %").arg(m_opacity->value()), opacityRow);
    m_opacityValue->setObjectName(QStringLiteral("VolumeValue"));
    m_opacityValue->setFixedWidth(40);
    m_opacityValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    opacityLayout->addWidget(m_opacity, 1);
    opacityLayout->addWidget(m_opacityValue);
    addRow(tr("Opacidad"), opacityRow);

    const auto applyGeometry = [this, item]() {
        if (m_updating || m_item != item || !m_x || !m_y || !m_w || !m_h)
            return;

        const QRectF rect(m_x->value(), m_y->value(),
                          qMax(1, m_w->value()), qMax(1, m_h->value()));
        item->setRect(rect);
        if (m_view)
            m_view->updateItem(item);
    };

    const auto applyRotation = [this, item](int value) {
        if (m_updating || m_item != item)
            return;
        item->setRotation(value);
        if (m_view)
            m_view->updateItem(item);
    };

    const auto applyOpacity = [this, item](int value) {
        if (m_updating || m_item != item)
            return;
        item->setOpacity(value / 100.0);
        if (m_opacityValue)
            m_opacityValue->setText(QStringLiteral("%1 %").arg(value));
        if (m_view)
            m_view->updateItem(item);
    };

    connect(m_x, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [applyGeometry](int) { applyGeometry(); });
    connect(m_y, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [applyGeometry](int) { applyGeometry(); });
    connect(m_w, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [applyGeometry](int) { applyGeometry(); });
    connect(m_h, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [applyGeometry](int) { applyGeometry(); });
    connect(m_rotation, QOverload<int>::of(&QSpinBox::valueChanged), this, applyRotation);
    connect(m_opacity, &QSlider::valueChanged, this, applyOpacity);

    if (item->type() == OverlayItem::Type::Image) {
        auto *imageItem = static_cast<ImageOverlayItem *>(item);

        addSection(tr("Imagen"));

        auto *path = new QLabel(QDir::toNativeSeparators(imageItem->sourcePath()), m_content);
        path->setObjectName(QStringLiteral("PropertyLabel"));
        path->setWordWrap(true);
        addFullRow(path);

        auto *keepAspect = new QCheckBox(tr("Mantener proporción"), m_content);
        keepAspect->setChecked(imageItem->keepAspect());
        addFullRow(keepAspect);
        connect(keepAspect, &QCheckBox::toggled, this, [this, imageItem](bool checked) {
            if (m_updating || m_item != imageItem)
                return;
            imageItem->setKeepAspect(checked);
            if (m_view)
                m_view->updateItem(imageItem);
        });

        addSection(tr("Recorte (%)"));

        const auto makeCropSpin = [this](int value, int minimum, int maximum) {
            auto *spin = new QSpinBox(m_content);
            spin->setRange(minimum, maximum);
            spin->setValue(value);
            return spin;
        };

        const QRectF crop = imageItem->crop();
        QSpinBox *cropX = makeCropSpin(qRound(crop.x() * 100), 0, 99);
        QSpinBox *cropY = makeCropSpin(qRound(crop.y() * 100), 0, 99);
        QSpinBox *cropW = makeCropSpin(qRound(crop.width() * 100), 1, 100);
        QSpinBox *cropH = makeCropSpin(qRound(crop.height() * 100), 1, 100);
        addRow(tr("X"), cropX);
        addRow(tr("Y"), cropY);
        addRow(tr("Ancho"), cropW);
        addRow(tr("Alto"), cropH);

        const auto applyCrop = [this, imageItem, cropX, cropY, cropW, cropH]() {
            if (m_updating || m_item != imageItem)
                return;
            imageItem->setCrop(QRectF(cropX->value() / 100.0,
                                      cropY->value() / 100.0,
                                      cropW->value() / 100.0,
                                      cropH->value() / 100.0));
            if (m_view)
                m_view->updateItem(imageItem);
        };

        connect(cropX, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [applyCrop](int) { applyCrop(); });
        connect(cropY, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [applyCrop](int) { applyCrop(); });
        connect(cropW, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [applyCrop](int) { applyCrop(); });
        connect(cropH, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [applyCrop](int) { applyCrop(); });
    } else {
        auto *textItem = static_cast<TextOverlayItem *>(item);

        addSection(item->type() == OverlayItem::Type::Clock ? tr("Reloj") : tr("Texto"));

        if (item->type() == OverlayItem::Type::Clock) {
            auto *clockItem = static_cast<ClockOverlayItem *>(item);

            auto *formatCombo = new QComboBox(m_content);
            formatCombo->setObjectName(QStringLiteral("Combo"));
            formatCombo->addItem(tr("Hora (HH:mm:ss)"), QStringLiteral("HH:mm:ss"));
            formatCombo->addItem(tr("Fecha + hora (dd-MM-yy)"),
                                 QStringLiteral("dd-MM-yy HH:mm:ss"));
            formatCombo->addItem(tr("Fecha + hora (dd/MM/yyyy)"),
                                 QStringLiteral("dd/MM/yyyy HH:mm:ss"));
            formatCombo->addItem(tr("Fecha + hora corta"),
                                 QStringLiteral("dd/MM/yyyy HH:mm"));
            formatCombo->addItem(tr("Fecha larga + hora"),
                                 QStringLiteral("dddd d 'de' MMMM 'de' yyyy HH:mm:ss"));
            formatCombo->addItem(tr("Solo fecha (dd/MM/yyyy)"),
                                 QStringLiteral("dd/MM/yyyy"));
            formatCombo->addItem(tr("Personalizado"), QString());

            int formatIndex = formatCombo->findData(clockItem->format());
            if (formatIndex < 0)
                formatIndex = formatCombo->count() - 1;
            formatCombo->setCurrentIndex(formatIndex);
            addRow(tr("Formato"), formatCombo);

            auto *pattern = new QLineEdit(clockItem->format(), m_content);
            pattern->setPlaceholderText(QStringLiteral("dd-MM-yy HH:mm:ss"));
            pattern->setToolTip(tr("Patrón de Qt: dd día, MM mes, yy/yyyy año, "
                                   "HH hora, mm minutos, ss segundos."));
            addRow(tr("Patrón"), pattern);

            auto *hint = new QLabel(tr("La fecha y la hora se actualizan cada segundo."),
                                    m_content);
            hint->setObjectName(QStringLiteral("SectionHint"));
            hint->setWordWrap(true);
            addFullRow(hint);

            const auto applyClockFormat = [this, clockItem, pattern]() {
                if (m_updating || m_item != clockItem)
                    return;

                QString value = pattern->text().trimmed();
                if (value.isEmpty())
                    value = QStringLiteral("HH:mm:ss");

                clockItem->setFormat(value);
                if (m_view)
                    m_view->notifyItemChanged(clockItem);
            };

            connect(formatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                    [this, clockItem, formatCombo, pattern, applyClockFormat](int) {
                        if (m_updating || m_item != clockItem)
                            return;

                        const QString preset = formatCombo->currentData().toString();
                        if (!preset.isEmpty()) {
                            const QSignalBlocker blocker(pattern);
                            pattern->setText(preset);
                        }
                        applyClockFormat();
                    });

            connect(pattern, &QLineEdit::textEdited, this,
                    [this, clockItem, formatCombo, applyClockFormat](const QString &) {
                        if (m_updating || m_item != clockItem)
                            return;

                        const int customIndex = formatCombo->findData(QString());
                        if (customIndex >= 0
                            && formatCombo->currentIndex() != customIndex) {
                            const QSignalBlocker blocker(formatCombo);
                            formatCombo->setCurrentIndex(customIndex);
                        }
                        applyClockFormat();
                    });
        }

        if (item->type() == OverlayItem::Type::Text) {
            auto *content = new QPlainTextEdit(textItem->text(), m_content);
            content->setFixedHeight(70);
            addFullRow(content);
            connect(content, &QPlainTextEdit::textChanged, this,
                    [this, textItem, content]() {
                        if (m_updating || m_item != textItem)
                            return;
                        textItem->setText(content->toPlainText());
                        if (m_view)
                            m_view->notifyItemChanged(textItem);
                    });
        }

        auto *font = new QFontComboBox(m_content);
        font->setCurrentFont(QFont(textItem->fontFamily()));
        addRow(tr("Fuente"), font);
        connect(font, &QFontComboBox::currentFontChanged, this,
                [this, textItem](const QFont &value) {
                    if (m_updating || m_item != textItem)
                        return;
                    textItem->setFontFamily(value.family());
                    if (m_view)
                        m_view->notifyItemChanged(textItem);
                });

        auto *size = new QSpinBox(m_content);
        size->setRange(8, 300);
        size->setSuffix(QStringLiteral(" px"));
        size->setValue(textItem->fontPixelSize());
        addRow(tr("Tamaño"), size);
        connect(size, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [this, textItem](int value) {
                    if (m_updating || m_item != textItem)
                        return;
                    textItem->setFontPixelSize(value);
                    if (m_view)
                        m_view->notifyItemChanged(textItem);
                });

        addRow(tr("Color"),
               createColorButton(textItem->textColor(), [this, textItem](const QColor &c) {
                   if (m_item != textItem)
                       return;
                   textItem->setTextColor(c);
                   if (m_view)
                       m_view->notifyItemChanged(textItem);
               }));

        auto *styleRow = new QWidget(m_content);
        auto *styleLayout = new QHBoxLayout(styleRow);
        styleLayout->setContentsMargins(0, 0, 0, 0);
        styleLayout->setSpacing(10);

        auto *bold = new QCheckBox(tr("Negrita"), styleRow);
        bold->setChecked(textItem->isBold());
        auto *italic = new QCheckBox(tr("Cursiva"), styleRow);
        italic->setChecked(textItem->isItalic());
        styleLayout->addWidget(bold);
        styleLayout->addWidget(italic);
        styleLayout->addStretch(1);
        addRow(tr("Estilo"), styleRow);

        connect(bold, &QCheckBox::toggled, this, [this, textItem](bool checked) {
            if (m_updating || m_item != textItem)
                return;
            textItem->setBold(checked);
            if (m_view)
                m_view->notifyItemChanged(textItem);
        });
        connect(italic, &QCheckBox::toggled, this, [this, textItem](bool checked) {
            if (m_updating || m_item != textItem)
                return;
            textItem->setItalic(checked);
            if (m_view)
                m_view->notifyItemChanged(textItem);
        });

        auto *alignment = new QComboBox(m_content);
        alignment->setObjectName(QStringLiteral("Combo"));
        alignment->addItem(tr("Izquierda"), static_cast<int>(Qt::AlignLeft));
        alignment->addItem(tr("Centro"), static_cast<int>(Qt::AlignHCenter));
        alignment->addItem(tr("Derecha"), static_cast<int>(Qt::AlignRight));
        const int alignmentIndex = alignment->findData(textItem->alignment().toInt());
        alignment->setCurrentIndex(alignmentIndex >= 0 ? alignmentIndex : 0);
        addRow(tr("Alineación"), alignment);
        connect(alignment, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this, textItem, alignment](int index) {
                    if (m_updating || m_item != textItem)
                        return;

                    Qt::Alignment value = Qt::AlignLeft;
                    if (index == 1)
                        value = Qt::AlignHCenter;
                    else if (index == 2)
                        value = Qt::AlignRight;

                    textItem->setAlignment(value);
                    if (m_view)
                        m_view->notifyItemChanged(textItem);
                    Q_UNUSED(alignment)
                });

        auto *outlineWidth = new QSpinBox(m_content);
        outlineWidth->setRange(0, 40);
        outlineWidth->setSuffix(QStringLiteral(" px"));
        outlineWidth->setValue(textItem->outlineWidth());
        addRow(tr("Contorno"), outlineWidth);
        connect(outlineWidth, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [this, textItem](int value) {
                    if (m_updating || m_item != textItem)
                        return;
                    textItem->setOutlineWidth(value);
                    if (m_view)
                        m_view->notifyItemChanged(textItem);
                });

        addRow(tr("Color contorno"),
               createColorButton(textItem->outlineColor(), [this, textItem](const QColor &c) {
                   if (m_item != textItem)
                       return;
                   textItem->setOutlineColor(c);
                   if (m_view)
                       m_view->notifyItemChanged(textItem);
               }));

        auto *shadow = new QCheckBox(tr("Activar sombra"), m_content);
        shadow->setChecked(textItem->shadowEnabled());
        addFullRow(shadow);
        connect(shadow, &QCheckBox::toggled, this, [this, textItem](bool checked) {
            if (m_updating || m_item != textItem)
                return;
            textItem->setShadowEnabled(checked);
            if (m_view)
                m_view->notifyItemChanged(textItem);
        });

        auto *offsetRow = new QWidget(m_content);
        auto *offsetLayout = new QHBoxLayout(offsetRow);
        offsetLayout->setContentsMargins(0, 0, 0, 0);
        offsetLayout->setSpacing(6);

        QSpinBox *offsetX = new QSpinBox(offsetRow);
        offsetX->setRange(-100, 100);
        offsetX->setValue(qRound(textItem->shadowOffset().x()));
        QSpinBox *offsetY = new QSpinBox(offsetRow);
        offsetY->setRange(-100, 100);
        offsetY->setValue(qRound(textItem->shadowOffset().y()));
        offsetLayout->addWidget(offsetX);
        offsetLayout->addWidget(offsetY);
        addRow(tr("Desplaz."), offsetRow);

        const auto applyOffset = [this, textItem, offsetX, offsetY]() {
            if (m_updating || m_item != textItem)
                return;
            textItem->setShadowOffset(QPointF(offsetX->value(), offsetY->value()));
            if (m_view)
                m_view->notifyItemChanged(textItem);
        };
        connect(offsetX, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [applyOffset](int) { applyOffset(); });
        connect(offsetY, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [applyOffset](int) { applyOffset(); });

        addRow(tr("Color sombra"),
               createColorButton(textItem->shadowColor(), [this, textItem](const QColor &c) {
                   if (m_item != textItem)
                       return;
                   textItem->setShadowColor(c);
                   if (m_view)
                       m_view->notifyItemChanged(textItem);
               }));

        auto *background = new QCheckBox(tr("Activar fondo"), m_content);
        background->setChecked(textItem->backgroundEnabled());
        addFullRow(background);
        connect(background, &QCheckBox::toggled, this, [this, textItem](bool checked) {
            if (m_updating || m_item != textItem)
                return;
            textItem->setBackgroundEnabled(checked);
            if (m_view)
                m_view->notifyItemChanged(textItem);
        });

        addRow(tr("Color fondo"),
               createColorButton(textItem->backgroundColor(), [this, textItem](const QColor &c) {
                   if (m_item != textItem)
                       return;
                   textItem->setBackgroundColor(c);
                   if (m_view)
                       m_view->notifyItemChanged(textItem);
               }));
    }

    m_layout->addStretch(1);
    m_updating = false;
}

void PropertiesPanel::updateGeometryFields()
{
    if (!m_item || !m_x || !m_y || !m_w || !m_h || !m_rotation || !m_opacity)
        return;

    m_updating = true;

    const QRectF rect = m_item->rect();
    m_x->setValue(qRound(rect.x()));
    m_y->setValue(qRound(rect.y()));
    m_w->setValue(qRound(rect.width()));
    m_h->setValue(qRound(rect.height()));
    m_rotation->setValue(qRound(m_item->rotation()));
    m_opacity->setValue(qRound(m_item->opacity() * 100));
    if (m_opacityValue)
        m_opacityValue->setText(QStringLiteral("%1 %").arg(m_opacity->value()));

    m_updating = false;
}
