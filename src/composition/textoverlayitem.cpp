#include "composition/textoverlayitem.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QSizeF>

TextOverlayItem::TextOverlayItem() : OverlayItem(Type::Text)
{
    m_name = QStringLiteral("Texto");
}

TextOverlayItem::~TextOverlayItem() = default;

QString TextOverlayItem::text() const
{
    return m_text;
}

void TextOverlayItem::setText(const QString &text)
{
    m_text = text;
}

QString TextOverlayItem::fontFamily() const
{
    return m_fontFamily;
}

void TextOverlayItem::setFontFamily(const QString &family)
{
    if (!family.isEmpty())
        m_fontFamily = family;
}

int TextOverlayItem::fontPixelSize() const
{
    return m_fontPixelSize;
}

void TextOverlayItem::setFontPixelSize(int pixels)
{
    m_fontPixelSize = qBound(1, pixels, 500);
}

QColor TextOverlayItem::textColor() const
{
    return m_textColor;
}

void TextOverlayItem::setTextColor(const QColor &color)
{
    if (color.isValid())
        m_textColor = color;
}

bool TextOverlayItem::isBold() const
{
    return m_bold;
}

void TextOverlayItem::setBold(bool bold)
{
    m_bold = bold;
}

bool TextOverlayItem::isItalic() const
{
    return m_italic;
}

void TextOverlayItem::setItalic(bool italic)
{
    m_italic = italic;
}

Qt::Alignment TextOverlayItem::alignment() const
{
    return m_alignment;
}

void TextOverlayItem::setAlignment(Qt::Alignment alignment)
{
    const Qt::Alignment horizontal = alignment
        & (Qt::AlignLeft | Qt::AlignRight | Qt::AlignHCenter | Qt::AlignJustify);
    m_alignment = horizontal ? horizontal : Qt::AlignLeft;
}

int TextOverlayItem::outlineWidth() const
{
    return m_outlineWidth;
}

void TextOverlayItem::setOutlineWidth(int width)
{
    m_outlineWidth = qBound(0, width, 40);
}

QColor TextOverlayItem::outlineColor() const
{
    return m_outlineColor;
}

void TextOverlayItem::setOutlineColor(const QColor &color)
{
    if (color.isValid())
        m_outlineColor = color;
}

bool TextOverlayItem::shadowEnabled() const
{
    return m_shadowEnabled;
}

void TextOverlayItem::setShadowEnabled(bool enabled)
{
    m_shadowEnabled = enabled;
}

QPointF TextOverlayItem::shadowOffset() const
{
    return m_shadowOffset;
}

void TextOverlayItem::setShadowOffset(const QPointF &offset)
{
    m_shadowOffset = offset;
}

QColor TextOverlayItem::shadowColor() const
{
    return m_shadowColor;
}

void TextOverlayItem::setShadowColor(const QColor &color)
{
    if (color.isValid())
        m_shadowColor = color;
}

bool TextOverlayItem::backgroundEnabled() const
{
    return m_backgroundEnabled;
}

void TextOverlayItem::setBackgroundEnabled(bool enabled)
{
    m_backgroundEnabled = enabled;
}

QColor TextOverlayItem::backgroundColor() const
{
    return m_backgroundColor;
}

void TextOverlayItem::setBackgroundColor(const QColor &color)
{
    if (color.isValid())
        m_backgroundColor = color;
}

QSizeF TextOverlayItem::defaultSize() const
{
    return QSizeF(720, 180);
}

QFont TextOverlayItem::buildFont() const
{
    QFont font(m_fontFamily);
    font.setPixelSize(qMax(1, m_fontPixelSize));
    font.setBold(m_bold);
    font.setItalic(m_italic);
    return font;
}

QStringList TextOverlayItem::wrapLines(const QFont &font) const
{
    QStringList lines;
    const QFontMetricsF metrics(font);
    const qreal maxWidth = qMax<qreal>(20.0, m_rect.width());

    const QStringList paragraphs = m_text.split(QLatin1Char('\n'));
    for (const QString &paragraph : paragraphs) {
        if (paragraph.isEmpty()) {
            lines.append(QString());
            continue;
        }

        const QStringList words = paragraph.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        QString current;

        for (const QString &word : words) {
            const QString candidate = current.isEmpty()
                ? word
                : current + QLatin1Char(' ') + word;

            if (current.isEmpty() || metrics.horizontalAdvance(candidate) <= maxWidth) {
                current = candidate;
            } else {
                lines.append(current);
                current = word;
            }
        }

        if (!current.isEmpty())
            lines.append(current);
    }

    if (lines.isEmpty())
        lines.append(QString());

    return lines;
}

QPainterPath TextOverlayItem::buildPath(const QFont &font) const
{
    QPainterPath path;
    const QFontMetricsF metrics(font);
    const QStringList lines = wrapLines(font);

    qreal y = m_rect.top() + metrics.ascent();

    for (const QString &line : lines) {
        const qreal width = metrics.horizontalAdvance(line);
        qreal x = m_rect.left();

        if (m_alignment & Qt::AlignHCenter)
            x = m_rect.center().x() - width / 2.0;
        else if (m_alignment & Qt::AlignRight)
            x = m_rect.right() - width;

        path.addText(x, y, font, line);
        y += metrics.height();
    }

    return path;
}

const QPainterPath &TextOverlayItem::cachedPath() const
{
    const QFont font = buildFont();

    if (m_pathCacheValid
        && m_cachedText == m_text
        && m_cachedFont == font
        && m_cachedRect == m_rect
        && m_cachedAlignment == m_alignment) {
        return m_cachedPath;
    }

    m_cachedPath = buildPath(font);
    m_cachedText = m_text;
    m_cachedFont = font;
    m_cachedRect = m_rect;
    m_cachedAlignment = m_alignment;
    m_pathCacheValid = true;
    m_outlineCacheValid = false;

    return m_cachedPath;
}

const QPainterPath &TextOverlayItem::cachedOutlinePath() const
{
    const QPainterPath &path = cachedPath();

    if (m_outlineWidth <= 0) {
        m_outlineCacheValid = false;
        return m_cachedOutlinePath;
    }

    if (m_outlineCacheValid && m_cachedOutlineWidth == m_outlineWidth)
        return m_cachedOutlinePath;

    QPainterPathStroker stroker;
    stroker.setWidth(m_outlineWidth);
    m_cachedOutlinePath = stroker.createStroke(path);
    m_cachedOutlineWidth = m_outlineWidth;
    m_outlineCacheValid = true;

    return m_cachedOutlinePath;
}

void TextOverlayItem::paint(QPainter *painter) const
{
    beginPaint(painter);

    if (m_backgroundEnabled)
        painter->fillRect(m_rect, m_backgroundColor);

    const QPainterPath &path = cachedPath();

    if (m_shadowEnabled) {
        painter->save();
        painter->translate(m_shadowOffset);
        painter->fillPath(path, m_shadowColor);
        painter->restore();
    }

    if (m_outlineWidth > 0)
        painter->fillPath(cachedOutlinePath(), m_outlineColor);

    painter->fillPath(path, m_textColor);

    endPaint(painter);
}

TextOverlayItem *TextOverlayItem::clone() const
{
    return new TextOverlayItem(*this);
}
