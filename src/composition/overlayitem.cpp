#include "composition/overlayitem.h"

#include <QPainter>

OverlayItem::OverlayItem(Type type) : m_type(type)
{
}

OverlayItem::~OverlayItem() = default;

OverlayItem::Type OverlayItem::type() const
{
    return m_type;
}

QString OverlayItem::typeName() const
{
    switch (m_type) {
    case Type::Text:
        return QStringLiteral("Texto");
    case Type::Image:
        return QStringLiteral("Imagen");
    case Type::Clock:
        return QStringLiteral("Reloj");
    }

    return QString();
}

QString OverlayItem::name() const
{
    return m_name;
}

void OverlayItem::setName(const QString &name)
{
    m_name = name;
}

bool OverlayItem::isVisible() const
{
    return m_visible;
}

void OverlayItem::setVisible(bool visible)
{
    m_visible = visible;
}

bool OverlayItem::isLocked() const
{
    return m_locked;
}

void OverlayItem::setLocked(bool locked)
{
    m_locked = locked;
}

qreal OverlayItem::opacity() const
{
    return m_opacity;
}

void OverlayItem::setOpacity(qreal opacity)
{
    m_opacity = qBound<qreal>(0.0, opacity, 1.0);
}

qreal OverlayItem::rotation() const
{
    return m_rotation;
}

void OverlayItem::setRotation(qreal degrees)
{
    m_rotation = degrees;
}

QRectF OverlayItem::rect() const
{
    return m_rect;
}

void OverlayItem::setRect(const QRectF &rect)
{
    QRectF normalized = rect.normalized();
    if (normalized.width() < 1.0)
        normalized.setWidth(1.0);
    if (normalized.height() < 1.0)
        normalized.setHeight(1.0);
    m_rect = normalized;
}

void OverlayItem::setPosition(const QPointF &topLeft)
{
    m_rect.moveTopLeft(topLeft);
}

void OverlayItem::moveBy(const QPointF &delta)
{
    m_rect.translate(delta);
}

QPointF OverlayItem::center() const
{
    return m_rect.center();
}

QTransform OverlayItem::transform() const
{
    const QPointF c = center();

    QTransform result;
    result.translate(c.x(), c.y());
    result.rotate(m_rotation);
    result.translate(-c.x(), -c.y());
    return result;
}

QPointF OverlayItem::mapToLocal(const QPointF &canvasPoint) const
{
    bool invertible = false;
    const QTransform inverse = transform().inverted(&invertible);
    if (!invertible)
        return canvasPoint;
    return inverse.map(canvasPoint);
}

bool OverlayItem::contains(const QPointF &canvasPoint) const
{
    return m_rect.contains(mapToLocal(canvasPoint));
}

QRectF OverlayItem::handleRect(Handle handle, qreal handleSize) const
{
    QPointF position;

    switch (handle) {
    case TopLeft:
        position = m_rect.topLeft();
        break;
    case Top:
        position = QPointF(m_rect.center().x(), m_rect.top());
        break;
    case TopRight:
        position = m_rect.topRight();
        break;
    case Right:
        position = QPointF(m_rect.right(), m_rect.center().y());
        break;
    case BottomRight:
        position = m_rect.bottomRight();
        break;
    case Bottom:
        position = QPointF(m_rect.center().x(), m_rect.bottom());
        break;
    case BottomLeft:
        position = m_rect.bottomLeft();
        break;
    case Left:
        position = QPointF(m_rect.left(), m_rect.center().y());
        break;
    case NoHandle:
        return QRectF();
    }

    return QRectF(position.x() - handleSize / 2.0,
                  position.y() - handleSize / 2.0,
                  handleSize, handleSize);
}

OverlayItem::Handle OverlayItem::handleAt(const QPointF &canvasPoint, qreal handleSize) const
{
    const QPointF local = mapToLocal(canvasPoint);

    const Handle handles[] = {
        TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left
    };

    for (Handle handle : handles) {
        if (handleRect(handle, handleSize).contains(local))
            return handle;
    }

    return NoHandle;
}

void OverlayItem::beginPaint(QPainter *painter) const
{
    painter->save();
    painter->setOpacity(painter->opacity() * m_opacity);
    painter->setTransform(transform(), true);
}

void OverlayItem::endPaint(QPainter *painter) const
{
    painter->restore();
}
