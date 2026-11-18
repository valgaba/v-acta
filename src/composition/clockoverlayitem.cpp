#include "composition/clockoverlayitem.h"

#include <QDateTime>
#include <QLocale>

ClockOverlayItem::ClockOverlayItem() : TextOverlayItem()
{
    m_type = Type::Clock;
    m_name = QStringLiteral("Reloj");
    m_fontPixelSize = 64;
    refreshTime();
}

ClockOverlayItem::~ClockOverlayItem() = default;

QString ClockOverlayItem::format() const
{
    return m_format;
}

void ClockOverlayItem::setFormat(const QString &format)
{
    const QString value = format.trimmed().isEmpty()
        ? QStringLiteral("HH:mm:ss")
        : format.trimmed();

    if (m_format == value) {
        refreshTime();
        return;
    }

    m_format = value;
    refreshTime();
}

void ClockOverlayItem::refreshTime()
{
    const QLocale locale(QLocale::Spanish, QLocale::Spain);
    setText(locale.toString(QDateTime::currentDateTime(), m_format));
}

QSizeF ClockOverlayItem::defaultSize() const
{
    return QSizeF(720, 140);
}

ClockOverlayItem *ClockOverlayItem::clone() const
{
    auto *copy = new ClockOverlayItem(*this);
    copy->refreshTime();
    return copy;
}
