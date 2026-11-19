#ifndef DIALOGFRAME_H
#define DIALOGFRAME_H

#include <QDialog>
#include <QPoint>
#include <QString>

class QEvent;
class QKeyEvent;
class QLabel;
class QVBoxLayout;
class QWidget;
class Frame;

/* Dialogo sin marco del sistema con la barra de titulo de RADIT:
   fondo #4e4d7a, titulo Label#PanelTitle y boton de cierre.
   Se puede arrastrar desde la barra y se cierra con Escape. */

class DialogFrame : public QDialog
{
    Q_OBJECT

public:
    explicit DialogFrame(const QString &title, QWidget *parent = nullptr);
    ~DialogFrame() override;

    void setTitle(const QString &title);

protected:
    QWidget *contentWidget() const;
    QVBoxLayout *contentLayout() const;

    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    Frame *m_titleBar = nullptr;
    QWidget *m_content = nullptr;
    QVBoxLayout *m_contentLayout = nullptr;
    QLabel *m_titleLabel = nullptr;
    QPoint m_dragOffset;
};

#endif // DIALOGFRAME_H
