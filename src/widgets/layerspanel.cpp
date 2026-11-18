#include "widgets/layerspanel.h"
#include "widgets/button.h"

#include "composition/compositionview.h"
#include "composition/overlayitem.h"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QSize>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace {

QIcon iconForType(OverlayItem::Type type)
{
    switch (type) {
    case OverlayItem::Type::Text:
        return QIcon(QStringLiteral(":/icons/text.svg"));
    case OverlayItem::Type::Image:
        return QIcon(QStringLiteral(":/icons/image.svg"));
    case OverlayItem::Type::Clock:
        return QIcon(QStringLiteral(":/icons/clock.svg"));
    }

    return QIcon();
}

} // namespace

LayersPanel::LayersPanel(QWidget *parent) : Panel(tr("Capas"), parent)
{
    bodyLayout()->setContentsMargins(6, 6, 6, 6);
    bodyLayout()->setSpacing(6);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("LayersTree"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({tr("Capa"), tr("Ver"), tr("Bloq.")});
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_tree->setAlternatingRowColors(false);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setEditTriggers(QAbstractItemView::DoubleClicked
                            | QAbstractItemView::EditKeyPressed);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    bodyLayout()->addWidget(m_tree, 1);

    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(4);

    const auto makeButton = [this, buttons](const QString &icon, const QString &tooltip) {
        auto *button = new Button(this);
        button->SetIcon(icon);
        button->setIconSize(QSize(16, 16));
        button->setFixedSize(28, 24);
        button->setToolTip(tooltip);
        button->setAccessibleName(tooltip);
        buttons->addWidget(button);
        return button;
    };

    m_up = makeButton(QStringLiteral("layer-up.svg"), tr("Subir capa"));
    m_down = makeButton(QStringLiteral("layer-down.svg"), tr("Bajar capa"));
    m_duplicate = makeButton(QStringLiteral("duplicate.svg"), tr("Duplicar capa"));
    m_remove = makeButton(QStringLiteral("trash.svg"), tr("Eliminar capa"));
    buttons->addStretch(1);

    bodyLayout()->addLayout(buttons);

    connect(m_tree, &QTreeWidget::itemSelectionChanged, this,
            &LayersPanel::handleSelectionChanged);
    connect(m_tree, &QTreeWidget::itemChanged, this, &LayersPanel::handleItemChanged);

    connect(m_up, &Button::clicked, this, [this]() {
        if (m_view && m_view->selectedItem())
            m_view->raiseItem(m_view->selectedItem());
    });
    connect(m_down, &Button::clicked, this, [this]() {
        if (m_view && m_view->selectedItem())
            m_view->lowerItem(m_view->selectedItem());
    });
    connect(m_duplicate, &Button::clicked, this, [this]() {
        if (m_view)
            m_view->duplicateSelected();
    });
    connect(m_remove, &Button::clicked, this, [this]() {
        if (m_view)
            m_view->removeSelected();
    });

    updateButtons();
}

LayersPanel::~LayersPanel() = default;

void LayersPanel::setCompositionView(CompositionView *view)
{
    if (m_view)
        disconnect(m_view, nullptr, this, nullptr);

    m_view = view;
    if (!m_view)
        return;

    connect(m_view, &CompositionView::itemsChanged, this, &LayersPanel::refresh);
    connect(m_view, &CompositionView::selectionChanged, this, [this](OverlayItem *) {
        syncSelection();
    });
    connect(m_view, &CompositionView::itemNameChanged, this, [this](OverlayItem *item) {
        QTreeWidgetItem *row = rowForItem(item);
        if (!row)
            return;
        m_updating = true;
        row->setText(0, item->name());
        m_updating = false;
    });

    refresh();
}

void LayersPanel::refresh()
{
    if (!m_view)
        return;

    m_updating = true;
    m_tree->clear();

    const QList<OverlayItem *> items = m_view->items();
    for (int index = items.size() - 1; index >= 0; --index) {
        OverlayItem *item = items.at(index);

        auto *row = new QTreeWidgetItem(m_tree);
        row->setText(0, item->name());
        row->setIcon(0, iconForType(item->type()));
        row->setFlags(row->flags() | Qt::ItemIsEditable | Qt::ItemIsUserCheckable);
        row->setCheckState(1, item->isVisible() ? Qt::Checked : Qt::Unchecked);
        row->setCheckState(2, item->isLocked() ? Qt::Checked : Qt::Unchecked);
        row->setData(0, Qt::UserRole,
                     QVariant::fromValue<quintptr>(reinterpret_cast<quintptr>(item)));
    }

    m_updating = false;

    syncSelection();
    updateButtons();
}

void LayersPanel::syncSelection()
{
    if (!m_view)
        return;

    m_updating = true;
    m_tree->clearSelection();

    OverlayItem *item = m_view->selectedItem();
    if (item) {
        QTreeWidgetItem *row = rowForItem(item);
        if (row) {
            m_tree->setCurrentItem(row);
            row->setSelected(true);
            m_tree->scrollToItem(row);
        }
    }

    m_updating = false;
    updateButtons();
}

void LayersPanel::updateButtons()
{
    const bool enabled = m_view != nullptr && m_view->selectedItem() != nullptr;

    m_up->setEnabled(enabled);
    m_down->setEnabled(enabled);
    m_duplicate->setEnabled(enabled);
    m_remove->setEnabled(enabled);
}

void LayersPanel::handleSelectionChanged()
{
    if (m_updating || !m_view)
        return;

    const QList<QTreeWidgetItem *> rows = m_tree->selectedItems();
    if (rows.isEmpty()) {
        m_view->selectItem(nullptr);
        updateButtons();
        return;
    }

    OverlayItem *item = itemForRow(rows.first());
    if (item)
        m_view->selectItem(item);

    updateButtons();
}

void LayersPanel::handleItemChanged(QTreeWidgetItem *row, int column)
{
    if (m_updating || !m_view || !row)
        return;

    OverlayItem *item = itemForRow(row);
    if (!item)
        return;

    if (column == 0) {
        if (item->name() != row->text(0))
            m_view->renameItem(item, row->text(0));
    } else if (column == 1) {
        m_view->setItemVisible(item, row->checkState(1) == Qt::Checked);
    } else if (column == 2) {
        m_view->setItemLocked(item, row->checkState(2) == Qt::Checked);
    }
}

OverlayItem *LayersPanel::itemForRow(QTreeWidgetItem *row) const
{
    if (!row)
        return nullptr;

    const quintptr value = row->data(0, Qt::UserRole).value<quintptr>();
    return reinterpret_cast<OverlayItem *>(value);
}

QTreeWidgetItem *LayersPanel::rowForItem(OverlayItem *item) const
{
    if (!item)
        return nullptr;

    for (int index = 0; index < m_tree->topLevelItemCount(); ++index) {
        QTreeWidgetItem *row = m_tree->topLevelItem(index);
        if (itemForRow(row) == item)
            return row;
    }

    return nullptr;
}
