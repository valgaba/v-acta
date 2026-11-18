#ifndef LAYERSPANEL_H
#define LAYERSPANEL_H

#include "widgets/panel.h"

class Button;
class CompositionView;
class OverlayItem;
class QTreeWidget;
class QTreeWidgetItem;

/* Lista de capas de la composicion: visibilidad, bloqueo, orden, nombre,
   duplicado y eliminacion. La seleccion se sincroniza con el lienzo. */

class LayersPanel : public Panel
{
    Q_OBJECT

public:
    explicit LayersPanel(QWidget *parent = nullptr);
    ~LayersPanel() override;

    void setCompositionView(CompositionView *view);

private:
    void refresh();
    void syncSelection();
    void updateButtons();
    void handleSelectionChanged();
    void handleItemChanged(QTreeWidgetItem *row, int column);
    OverlayItem *itemForRow(QTreeWidgetItem *row) const;
    QTreeWidgetItem *rowForItem(OverlayItem *item) const;

    CompositionView *m_view = nullptr;
    QTreeWidget *m_tree = nullptr;
    Button *m_up = nullptr;
    Button *m_down = nullptr;
    Button *m_duplicate = nullptr;
    Button *m_remove = nullptr;
    bool m_updating = false;
};

#endif // LAYERSPANEL_H
