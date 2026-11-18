#ifndef PREVIEWPANEL_H
#define PREVIEWPANEL_H

#include "widgets/panel.h"

class CompositionView;

/* Area central de trabajo: aloja el lienzo de composicion, que dibuja el video
   y los elementos superpuestos. */

class PreviewPanel : public Panel
{
    Q_OBJECT

public:
    explicit PreviewPanel(QWidget *parent = nullptr);
    ~PreviewPanel() override;

    CompositionView *composition() const;

private:
    CompositionView *m_composition = nullptr;
};

#endif // PREVIEWPANEL_H
