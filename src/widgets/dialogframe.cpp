#include "widgets/dialogframe.h"
#include "widgets/button.h"
#include "widgets/frame.h"
#include "widgets/label.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSize>
#include <QVBoxLayout>
#include <QWidget>

DialogFrame::DialogFrame(const QString &title, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(title);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setWindowModality(Qt::WindowModal);
    setSizeGripEnabled(false);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_titleBar = new Frame(this);
    m_titleBar->setObjectName(QStringLiteral("framebarra"));
    m_titleBar->setFixedHeight(25);
    m_titleBar->installEventFilter(this);

    auto *barLayout = new QHBoxLayout(m_titleBar);
    barLayout->setContentsMargins(0, 0, 0, 0);
    barLayout->setSpacing(0);

    auto *titleLabel = new Label(m_titleBar);
    titleLabel->setObjectName(QStringLiteral("PanelTitle"));
    titleLabel->setText(title);
    titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_titleLabel = titleLabel;
    barLayout->addWidget(titleLabel);
    barLayout->addStretch(1);

    auto *closeButton = new Button(m_titleBar);
    closeButton->setObjectName(QStringLiteral("PanelCloseButton"));
    closeButton->setFixedSize(15, 15);
    closeButton->SetIcon(QStringLiteral("Close-hover.svg"));
    closeButton->setIconSize(QSize(15, 15));
    closeButton->setToolTip(tr("Cerrar"));
    closeButton->setAccessibleName(tr("Cerrar"));
    connect(closeButton, &Button::clicked, this, &QWidget::close);
    barLayout->addWidget(closeButton);

    rootLayout->addWidget(m_titleBar);

    m_content = new QWidget(this);
    m_content->setObjectName(QStringLiteral("DialogContent"));
    m_contentLayout = new QVBoxLayout(m_content);
    m_contentLayout->setContentsMargins(12, 10, 12, 10);
    m_contentLayout->setSpacing(10);
    rootLayout->addWidget(m_content, 1);
}

DialogFrame::~DialogFrame() = default;

void DialogFrame::setTitle(const QString &title)
{
    setWindowTitle(title);
    if (m_titleLabel)
        m_titleLabel->setText(title);
}

QWidget *DialogFrame::contentWidget() const
{
    return m_content;
}

QVBoxLayout *DialogFrame::contentLayout() const
{
    return m_contentLayout;
}

bool DialogFrame::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_titleBar && event->type() == QEvent::MouseButtonPress) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            m_dragOffset = mouse->globalPosition().toPoint() - frameGeometry().topLeft();
            return true;
        }
    } else if (watched == m_titleBar && event->type() == QEvent::MouseMove) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->buttons() & Qt::LeftButton) {
            move(mouse->globalPosition().toPoint() - m_dragOffset);
            return true;
        }
    }

    return QDialog::eventFilter(watched, event);
}

void DialogFrame::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }

    QDialog::keyPressEvent(event);
}
