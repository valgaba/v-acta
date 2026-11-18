#ifndef PROPERTIESPANEL_H
#define PROPERTIESPANEL_H

#include "widgets/panel.h"

#include <QColor>
#include <functional>

class CompositionView;
class OverlayItem;
class QLabel;
class QLineEdit;
class QScrollArea;
class QSlider;
class QSpinBox;
class QVBoxLayout;
class QWidget;

/* Propiedades del elemento seleccionado. El formulario se reconstruye al
   cambiar de capa y sus controles escriben directamente en el elemento. */

class PropertiesPanel : public Panel
{
    Q_OBJECT

public:
    explicit PropertiesPanel(QWidget *parent = nullptr);
    ~PropertiesPanel() override;

    void setCompositionView(CompositionView *view);

private:
    void rebuild();
    void clearForm();
    void addSection(const QString &title);
    void addRow(const QString &label, QWidget *field);
    void addFullRow(QWidget *field);
    QWidget *createColorButton(const QColor &color,
                               const std::function<void(const QColor &)> &onChange);
    void updateGeometryFields();

    CompositionView *m_view = nullptr;
    OverlayItem *m_item = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_content = nullptr;
    QVBoxLayout *m_layout = nullptr;

    QLineEdit *m_nameEdit = nullptr;
    QSpinBox *m_x = nullptr;
    QSpinBox *m_y = nullptr;
    QSpinBox *m_w = nullptr;
    QSpinBox *m_h = nullptr;
    QSpinBox *m_rotation = nullptr;
    QSlider *m_opacity = nullptr;
    QLabel *m_opacityValue = nullptr;
    bool m_updating = false;
};

#endif // PROPERTIESPANEL_H
