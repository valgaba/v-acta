#include "widgets/panel.h"
#include "widgets/button.h"
#include "widgets/label.h"

#include <QHBoxLayout>
#include <QSize>
#include <QSizePolicy>
#include <QVBoxLayout>
#include <QWidget>

Panel::Panel(const QString &title, QWidget *parent) : Frame(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_titleBar = new Frame(this);
    m_titleBar->setObjectName(QStringLiteral("framebarra"));
    m_titleBar->setFixedHeight(25);

    auto *barLayout = new QHBoxLayout(m_titleBar);
    barLayout->setContentsMargins(0, 0, 0, 0);
    barLayout->setSpacing(0);

    m_title = new Label(m_titleBar);
    m_title->setObjectName(QStringLiteral("PanelTitle"));
    m_title->setText(title);
    m_title->setWordWrap(false);
    barLayout->addWidget(m_title);
    barLayout->addStretch(1);

    m_closeButton = new Button(m_titleBar);
    m_closeButton->setObjectName(QStringLiteral("PanelCloseButton"));
    m_closeButton->setFixedSize(15, 15);
    m_closeButton->SetIcon(QStringLiteral("Close-hover.svg"));
    m_closeButton->setIconSize(QSize(15, 15));
    m_closeButton->setToolTip(tr("Ocultar panel"));
    m_closeButton->setAccessibleName(tr("Ocultar panel"));
    barLayout->addWidget(m_closeButton);

    connect(m_closeButton, &Button::clicked, this, [this]() {
        hide();
        emit closeRequested();
    });

    rootLayout->addWidget(m_titleBar);

    m_body = new QWidget(this);
    m_body->setObjectName(QStringLiteral("PanelBody"));
    m_bodyLayout = new QVBoxLayout(m_body);
    m_bodyLayout->setContentsMargins(8, 6, 8, 6);
    m_bodyLayout->setSpacing(6);
    rootLayout->addWidget(m_body, 1);
}

Panel::~Panel() = default;

QWidget *Panel::body() const
{
    return m_body;
}

QVBoxLayout *Panel::bodyLayout() const
{
    return m_bodyLayout;
}

Label *Panel::titleLabel() const
{
    return m_title;
}

void Panel::setTitle(const QString &title)
{
    if (m_title)
        m_title->setText(title);
}
