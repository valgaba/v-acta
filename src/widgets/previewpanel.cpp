#include "widgets/previewpanel.h"
#include "composition/compositionview.h"

#include <QVBoxLayout>

PreviewPanel::PreviewPanel(QWidget *parent) : Panel(tr("Previsualización"), parent)
{
    setMinimumWidth(320);
    setMinimumHeight(240);
    bodyLayout()->setContentsMargins(0, 0, 0, 0);
    bodyLayout()->setSpacing(0);

    m_composition = new CompositionView(this);
    bodyLayout()->addWidget(m_composition);
}

PreviewPanel::~PreviewPanel() = default;

CompositionView *PreviewPanel::composition() const
{
    return m_composition;
}
