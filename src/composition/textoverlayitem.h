#ifndef TEXTOVERLAYITEM_H
#define TEXTOVERLAYITEM_H

#include "composition/overlayitem.h"

#include <QColor>
#include <QFont>
#include <QPainterPath>
#include <QStringList>
#include <Qt>

class QPainter;

/* Texto configurable de la composicion: fuente, tamano, color, negrita,
   cursiva, alineacion, contorno, sombra y fondo. */

class TextOverlayItem : public OverlayItem
{
public:
    TextOverlayItem();
    ~TextOverlayItem() override;

    QString text() const;
    void setText(const QString &text);

    QString fontFamily() const;
    void setFontFamily(const QString &family);

    int fontPixelSize() const;
    void setFontPixelSize(int pixels);

    QColor textColor() const;
    void setTextColor(const QColor &color);

    bool isBold() const;
    void setBold(bool bold);

    bool isItalic() const;
    void setItalic(bool italic);

    Qt::Alignment alignment() const;
    void setAlignment(Qt::Alignment alignment);

    int outlineWidth() const;
    void setOutlineWidth(int width);

    QColor outlineColor() const;
    void setOutlineColor(const QColor &color);

    bool shadowEnabled() const;
    void setShadowEnabled(bool enabled);

    QPointF shadowOffset() const;
    void setShadowOffset(const QPointF &offset);

    QColor shadowColor() const;
    void setShadowColor(const QColor &color);

    bool backgroundEnabled() const;
    void setBackgroundEnabled(bool enabled);

    QColor backgroundColor() const;
    void setBackgroundColor(const QColor &color);

    QSizeF defaultSize() const override;
    void paint(QPainter *painter) const override;
    TextOverlayItem *clone() const override;

protected:
    QFont buildFont() const;
    QStringList wrapLines(const QFont &font) const;
    QPainterPath buildPath(const QFont &font) const;
    const QPainterPath &cachedPath() const;
    const QPainterPath &cachedOutlinePath() const;

    QString m_text = QStringLiteral("Texto");
    QString m_fontFamily = QStringLiteral("Segoe UI");
    int m_fontPixelSize = 64;
    QColor m_textColor = Qt::white;
    bool m_bold = false;
    bool m_italic = false;
    Qt::Alignment m_alignment = Qt::AlignLeft;
    int m_outlineWidth = 0;
    QColor m_outlineColor = Qt::black;
    bool m_shadowEnabled = false;
    QPointF m_shadowOffset = QPointF(4, 4);
    QColor m_shadowColor = QColor(0, 0, 0, 160);
    bool m_backgroundEnabled = false;
    QColor m_backgroundColor = QColor(0, 0, 0, 160);

    mutable bool m_pathCacheValid = false;
    mutable QString m_cachedText;
    mutable QFont m_cachedFont;
    mutable QRectF m_cachedRect;
    mutable Qt::Alignment m_cachedAlignment = Qt::AlignLeft;
    mutable QPainterPath m_cachedPath;

    mutable bool m_outlineCacheValid = false;
    mutable int m_cachedOutlineWidth = -1;
    mutable QPainterPath m_cachedOutlinePath;
};

#endif // TEXTOVERLAYITEM_H
