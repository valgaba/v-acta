#ifndef PANEL_H
#define PANEL_H

#include "widgets/frame.h"

class QVBoxLayout;
class Label;
class Button;

/* Panel de trabajo con la estructura de RADIT:
   - barra de titulo "framebarra" de 25 px
   - titulo Label#PanelTitle
   - boton de cierre 15x15
   - cuerpo configurable

   Las clases concretas de cada panel (dispositivos, capas, propiedades...)
   se apoyan en esta base para que todos compartan el mismo aspecto. */

class Panel : public Frame
{
    Q_OBJECT

public:
    explicit Panel(const QString &title, QWidget *parent = nullptr);
    ~Panel() override;

    QWidget *body() const;
    QVBoxLayout *bodyLayout() const;
    Label *titleLabel() const;
    void setTitle(const QString &title);

signals:
    void closeRequested();

private:
    Frame *m_titleBar = nullptr;
    Label *m_title = nullptr;
    Button *m_closeButton = nullptr;
    QWidget *m_body = nullptr;
    QVBoxLayout *m_bodyLayout = nullptr;
};

#endif // PANEL_H
