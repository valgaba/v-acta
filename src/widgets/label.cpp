#include "widgets/label.h"

Label::Label(QWidget *parent) : QLabel(parent)
{
    setObjectName(QStringLiteral("Label"));
}

Label::Label(const QString &text, QWidget *parent) : QLabel(text, parent)
{
    setObjectName(QStringLiteral("Label"));
}

Label::~Label() = default;
