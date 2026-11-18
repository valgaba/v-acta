#include "widgets/button.h"

#include <QFont>
#include <QIcon>
#include <QSize>

Button::Button(QWidget *parent) : QPushButton(parent)
{
    setObjectName(QStringLiteral("Button"));

    QFont font;
    font.setPointSize(12);
    font.setBold(false);
    setFont(font);

    setCheckable(false);
    setCursor(QCursor(Qt::PointingHandCursor));
}

Button::~Button() = default;

void Button::SetIcon(const QString &file)
{
    QIcon icon;
    icon.addFile(QStringLiteral(":/icons/") + file, QSize(), QIcon::Normal, QIcon::Off);
    setIcon(icon);
    setIconSize(QSize(25, 25));
}
