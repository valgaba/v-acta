#ifndef OVERLAYITEM_H
#define OVERLAYITEM_H

#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTransform>

class QPainter;

/* Elemento de composicion sobre el video.

   El rectangulo se guarda en coordenadas del lienzo (por defecto 1920x1080) y
   la rotacion se aplica alrededor de su centro. La vista dibuja los tiradores
   de seleccion y redimensiona los elementos sin rotacion. */

class OverlayItem
{
public:
    enum class Type { Text, Image, Clock };

    enum Handle {
        NoHandle,
        TopLeft,
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left
    };

    explicit OverlayItem(Type type);
    virtual ~OverlayItem();

    Type type() const;
    QString typeName() const;

    QString name() const;
    void setName(const QString &name);

    bool isVisible() const;
    void setVisible(bool visible);

    bool isLocked() const;
    void setLocked(bool locked);

    qreal opacity() const;
    void setOpacity(qreal opacity);

    qreal rotation() const;
    void setRotation(qreal degrees);

    QRectF rect() const;
    void setRect(const QRectF &rect);
    void setPosition(const QPointF &topLeft);
    void moveBy(const QPointF &delta);

    QPointF center() const;
    QTransform transform() const;
    QPointF mapToLocal(const QPointF &canvasPoint) const;

    bool contains(const QPointF &canvasPoint) const;

    virtual QSizeF defaultSize() const = 0;
    virtual void paint(QPainter *painter) const = 0;
    virtual OverlayItem *clone() const = 0;

    QRectF handleRect(Handle handle, qreal handleSize) const;
    Handle handleAt(const QPointF &canvasPoint, qreal handleSize) const;

protected:
    void beginPaint(QPainter *painter) const;
    void endPaint(QPainter *painter) const;

    Type m_type;
    QString m_name;
    bool m_visible = true;
    bool m_locked = false;
    qreal m_opacity = 1.0;
    qreal m_rotation = 0.0;
    QRectF m_rect;
};

#endif // OVERLAYITEM_H
