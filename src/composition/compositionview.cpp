#include "composition/compositionview.h"

#include "composition/clockoverlayitem.h"
#include "composition/imageoverlayitem.h"
#include "composition/overlayitem.h"
#include "composition/textoverlayitem.h"

#include <QColor>
#include <QContextMenuEvent>
#include <QFont>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QSizeF>
#include <QSizePolicy>
#include <QTimer>
#include <QtAlgorithms>

namespace {

constexpr int kMinItemSize = 20;

} // namespace

CompositionView::CompositionView(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("CompositionCanvas"));
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_canvasSize = QSize(1920, 1080);
    m_placeholderText = tr("Sin señal de vídeo");

    m_clockTimer = new QTimer(this);
    m_clockTimer->setInterval(1000);
    connect(m_clockTimer, &QTimer::timeout, this, [this]() {
        bool hasClock = false;
        for (OverlayItem *item : m_items) {
            if (item->type() == OverlayItem::Type::Clock) {
                static_cast<ClockOverlayItem *>(item)->refreshTime();
                hasClock = true;
            }
        }
        if (hasClock)
            update();
    });
    m_clockTimer->start();
}

CompositionView::~CompositionView()
{
    qDeleteAll(m_items);
    m_items.clear();
}

void CompositionView::setVideoImage(const QImage &image)
{
    if (!m_videoEnabled)
        return;

    m_video = image;
    update();
}

void CompositionView::clearVideo()
{
    m_video = QImage();
    update();
}

void CompositionView::setVideoEnabled(bool enabled)
{
    if (m_videoEnabled == enabled)
        return;

    m_videoEnabled = enabled;
    if (!enabled)
        m_video = QImage();
    update();
}

bool CompositionView::isVideoEnabled() const
{
    return m_videoEnabled;
}

void CompositionView::setPlaceholder(const QString &text)
{
    if (m_placeholderText == text)
        return;

    m_placeholderText = text;
    if (m_video.isNull())
        update();
}

void CompositionView::setCanvasSize(const QSize &size)
{
    if (!size.isValid() || size.isEmpty())
        return;

    m_canvasSize = size;
    update();
}

QSize CompositionView::canvasSize() const
{
    return m_canvasSize;
}

QList<OverlayItem *> CompositionView::items() const
{
    return m_items;
}

OverlayItem *CompositionView::selectedItem() const
{
    return m_selected;
}

void CompositionView::selectItem(OverlayItem *item)
{
    if (m_selected == item)
        return;

    m_selected = item;
    update();
    emit selectionChanged(item);
}

TextOverlayItem *CompositionView::addText(const QString &text)
{
    auto *item = new TextOverlayItem;
    item->setText(text.isEmpty() ? tr("Texto") : text);
    item->setName(tr("Texto %1").arg(++m_textCount));
    addItemInternal(item);
    return item;
}

ImageOverlayItem *CompositionView::addImage(const QString &path, QString *error)
{
    auto *item = new ImageOverlayItem;
    if (!item->load(path, error)) {
        delete item;
        return nullptr;
    }

    item->setName(tr("Imagen %1").arg(++m_imageCount));
    addItemInternal(item);
    return item;
}

ClockOverlayItem *CompositionView::addClock()
{
    auto *item = new ClockOverlayItem;
    item->setName(tr("Reloj %1").arg(++m_clockCount));
    addItemInternal(item);
    return item;
}

void CompositionView::refreshClocks()
{
    for (OverlayItem *item : m_items) {
        if (item->type() == OverlayItem::Type::Clock)
            static_cast<ClockOverlayItem *>(item)->refreshTime();
    }
    update();
}

void CompositionView::addItemInternal(OverlayItem *item)
{
    const QSizeF size = item->defaultSize();
    const QPointF topLeft((m_canvasSize.width() - size.width()) / 2.0,
                          (m_canvasSize.height() - size.height()) / 2.0);
    item->setRect(QRectF(topLeft, size));

    m_items.append(item);
    emit itemsChanged();
    selectItem(item);
    update();
}

void CompositionView::removeItem(OverlayItem *item)
{
    const int index = m_items.indexOf(item);
    if (index < 0)
        return;

    if (m_selected == item) {
        m_selected = nullptr;
        emit selectionChanged(nullptr);
    }

    m_items.removeAt(index);
    delete item;

    emit itemsChanged();
    update();
}

void CompositionView::removeSelected()
{
    if (m_selected && !m_selected->isLocked())
        removeItem(m_selected);
}

void CompositionView::duplicateItem(OverlayItem *item)
{
    if (!item)
        return;

    OverlayItem *copy = item->clone();
    copy->setName(item->name() + tr(" copia"));
    copy->setPosition(item->rect().topLeft() + QPointF(24, 24));

    const int index = m_items.indexOf(item);
    if (index >= 0)
        m_items.insert(index + 1, copy);
    else
        m_items.append(copy);

    copy->setLocked(false);
    copy->setVisible(true);
    emit itemsChanged();
    selectItem(copy);
    update();
}

void CompositionView::duplicateSelected()
{
    if (m_selected)
        duplicateItem(m_selected);
}

void CompositionView::raiseItem(OverlayItem *item)
{
    const int index = m_items.indexOf(item);
    if (index < 0 || index >= m_items.size() - 1)
        return;

    m_items.swapItemsAt(index, index + 1);
    emit itemsChanged();
    update();
}

void CompositionView::lowerItem(OverlayItem *item)
{
    const int index = m_items.indexOf(item);
    if (index <= 0)
        return;

    m_items.swapItemsAt(index, index - 1);
    emit itemsChanged();
    update();
}

void CompositionView::centerItem(OverlayItem *item)
{
    if (!item)
        return;

    const QSizeF size = item->rect().size();
    const QPointF topLeft((m_canvasSize.width() - size.width()) / 2.0,
                          (m_canvasSize.height() - size.height()) / 2.0);

    item->setPosition(topLeft);
    update();
    emit itemGeometryChanged(item);
}

void CompositionView::updateItem(OverlayItem *item)
{
    Q_UNUSED(item)
    update();
}

void CompositionView::notifyItemChanged(OverlayItem *item)
{
    update();
    emit itemAppearanceChanged(item);
}

void CompositionView::renameItem(OverlayItem *item, const QString &name)
{
    if (!item)
        return;

    item->setName(name);
    emit itemNameChanged(item);
}

void CompositionView::setItemVisible(OverlayItem *item, bool visible)
{
    if (!item)
        return;

    item->setVisible(visible);
    if (!visible && m_selected == item)
        selectItem(nullptr);
    update();
}

void CompositionView::setItemLocked(OverlayItem *item, bool locked)
{
    if (!item)
        return;

    item->setLocked(locked);
    update();
}

QImage CompositionView::renderFrame(const QSize &size) const
{
    const QSize targetSize = (size.isValid() && !size.isEmpty()) ? size : m_canvasSize;

    QImage image(targetSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF target(0, 0, targetSize.width(), targetSize.height());
    if (m_videoEnabled)
        drawVideo(&painter, target);

    QTransform transform;
    transform.scale(static_cast<qreal>(targetSize.width()) / m_canvasSize.width(),
                    static_cast<qreal>(targetSize.height()) / m_canvasSize.height());
    painter.setTransform(transform, true);

    drawItems(&painter);
    painter.end();

    return image;
}

QRectF CompositionView::canvasTargetRect() const
{
    if (width() <= 0 || height() <= 0 || m_canvasSize.isEmpty())
        return QRectF();

    QSizeF scaled = QSizeF(m_canvasSize).scaled(QSizeF(size()), Qt::KeepAspectRatio);
    return QRectF((width() - scaled.width()) / 2.0,
                  (height() - scaled.height()) / 2.0,
                  scaled.width(), scaled.height());
}

QTransform CompositionView::canvasTransform() const
{
    QTransform transform;
    const QRectF target = canvasTargetRect();
    if (target.isEmpty())
        return transform;

    transform.translate(target.left(), target.top());
    transform.scale(target.width() / m_canvasSize.width(),
                    target.height() / m_canvasSize.height());
    return transform;
}

qreal CompositionView::viewScale() const
{
    const QRectF target = canvasTargetRect();
    if (target.isEmpty() || m_canvasSize.isEmpty())
        return 1.0;
    return target.width() / m_canvasSize.width();
}

QPointF CompositionView::toCanvas(const QPoint &position) const
{
    bool invertible = false;
    const QTransform inverse = canvasTransform().inverted(&invertible);
    if (!invertible)
        return QPointF();
    return inverse.map(QPointF(position));
}

OverlayItem *CompositionView::itemAt(const QPointF &canvasPoint) const
{
    for (int index = m_items.size() - 1; index >= 0; --index) {
        OverlayItem *item = m_items.at(index);
        if (item->isVisible() && !item->isLocked() && item->contains(canvasPoint))
            return item;
    }

    return nullptr;
}

void CompositionView::drawVideo(QPainter *painter, const QRectF &target) const
{
    if (m_video.isNull())
        return;

    QSizeF scaled = QSizeF(m_video.size()).scaled(target.size(), Qt::KeepAspectRatio);
    const QRectF videoRect(target.center().x() - scaled.width() / 2.0,
                           target.center().y() - scaled.height() / 2.0,
                           scaled.width(), scaled.height());

    painter->drawImage(videoRect, m_video);
}

void CompositionView::drawItems(QPainter *painter) const
{
    for (OverlayItem *item : m_items) {
        if (item->isVisible())
            item->paint(painter);
    }
}

void CompositionView::drawSelection(QPainter *painter) const
{
    if (!m_selected || !m_selected->isVisible())
        return;

    const qreal scale = qMax<qreal>(0.0001, viewScale());
    const qreal handleSize = 9.0 / scale;

    painter->save();
    painter->setTransform(m_selected->transform(), true);

    QPen framePen(m_selected->isLocked() ? QColor(QStringLiteral("#8a8d96"))
                                         : QColor(QStringLiteral("#3ad5ff")));
    framePen.setWidthF(1.0 / scale);
    framePen.setStyle(Qt::DashLine);
    painter->setPen(framePen);
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(m_selected->rect());

    if (!m_selected->isLocked() && qAbs(m_selected->rotation()) < 0.01) {
        QPen handlePen(QColor(QStringLiteral("#181e2c")));
        handlePen.setWidthF(1.0 / scale);
        painter->setPen(handlePen);
        painter->setBrush(QColor(QStringLiteral("#3ad5ff")));

        const OverlayItem::Handle handles[] = {
            OverlayItem::TopLeft, OverlayItem::Top,
            OverlayItem::TopRight, OverlayItem::Right,
            OverlayItem::BottomRight, OverlayItem::Bottom,
            OverlayItem::BottomLeft, OverlayItem::Left
        };

        for (OverlayItem::Handle handle : handles)
            painter->drawRect(m_selected->handleRect(handle, handleSize));
    }

    painter->restore();
}

void CompositionView::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.fillRect(rect(), Qt::black);

    const QRectF target = canvasTargetRect();
    if (m_videoEnabled)
        drawVideo(&painter, target);

    if ((!m_videoEnabled || m_video.isNull()) && m_items.isEmpty()) {
        painter.setPen(QColor(QStringLiteral("#686b74")));
        QFont font = painter.font();
        font.setPixelSize(14);
        painter.setFont(font);
        painter.drawText(target, Qt::AlignCenter, m_placeholderText);
    }

    painter.save();
    painter.setTransform(canvasTransform(), true);
    drawItems(&painter);
    drawSelection(&painter);
    painter.restore();
}

void CompositionView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    setFocus(Qt::MouseFocusReason);

    const QPointF canvas = toCanvas(event->pos());

    if (m_selected && !m_selected->isLocked() && qAbs(m_selected->rotation()) < 0.01) {
        const qreal handleSize = 9.0 / qMax<qreal>(0.0001, viewScale());
        const OverlayItem::Handle handle = m_selected->handleAt(canvas, handleSize);
        if (handle != OverlayItem::NoHandle) {
            beginResize(m_selected, handle, canvas);
            return;
        }
    }

    OverlayItem *hit = itemAt(canvas);
    if (hit != m_selected)
        selectItem(hit);

    if (hit && !hit->isLocked()) {
        m_moving = true;
        m_moveOffset = canvas - hit->rect().topLeft();
        setCursor(Qt::SizeAllCursor);
    }
}

void CompositionView::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF canvas = toCanvas(event->pos());

    if (m_resizing) {
        updateResize(canvas);
        return;
    }

    if (m_moving && m_selected && !m_selected->isLocked()) {
        m_selected->setPosition(canvas - m_moveOffset);
        update();
        emitGeometry();
        return;
    }

    updateCursor(canvas);
}

void CompositionView::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_moving || m_resizing) {
        m_moving = false;
        m_resizing = false;
        m_resizeHandle = OverlayItem::NoHandle;
        unsetCursor();

        // Evita que un elemento quede completamente fuera del lienzo y se
        // vuelva inalcanzable con el raton.
        const QRectF canvasRect(0, 0, m_canvasSize.width(), m_canvasSize.height());
        if (m_selected && !canvasRect.intersects(m_selected->rect()))
            centerItem(m_selected);

        emitGeometry();
    }

    QWidget::mouseReleaseEvent(event);
}

void CompositionView::mouseDoubleClickEvent(QMouseEvent *event)
{
    const QPointF canvas = toCanvas(event->pos());
    OverlayItem *hit = itemAt(canvas);

    if (hit) {
        selectItem(hit);
        if (hit->type() == OverlayItem::Type::Text)
            emit textEditRequested(static_cast<TextOverlayItem *>(hit));
    }

    QWidget::mouseDoubleClickEvent(event);
}

void CompositionView::contextMenuEvent(QContextMenuEvent *event)
{
    const QPointF canvas = toCanvas(event->pos());
    OverlayItem *hit = itemAt(canvas);
    if (hit)
        selectItem(hit);

    emit contextMenuRequested(event->globalPos());
    event->accept();
}

void CompositionView::keyPressEvent(QKeyEvent *event)
{
    if (!m_selected) {
        QWidget::keyPressEvent(event);
        return;
    }

    if (event->key() == Qt::Key_Escape) {
        selectItem(nullptr);
        return;
    }

    if (m_selected->isLocked()) {
        QWidget::keyPressEvent(event);
        return;
    }

    if (event->key() == Qt::Key_Delete) {
        removeSelected();
        return;
    }

    if (event->key() == Qt::Key_D
        && event->modifiers().testFlag(Qt::ControlModifier)) {
        duplicateSelected();
        return;
    }

    QPointF delta;
    const qreal step = event->modifiers().testFlag(Qt::ShiftModifier) ? 10.0 : 1.0;

    switch (event->key()) {
    case Qt::Key_Left:
        delta = QPointF(-step, 0);
        break;
    case Qt::Key_Right:
        delta = QPointF(step, 0);
        break;
    case Qt::Key_Up:
        delta = QPointF(0, -step);
        break;
    case Qt::Key_Down:
        delta = QPointF(0, step);
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }

    m_selected->moveBy(delta);
    update();
    emitGeometry();
}

void CompositionView::beginResize(OverlayItem *item, OverlayItem::Handle handle,
                                  const QPointF &canvasPoint)
{
    m_resizing = true;
    m_resizeHandle = handle;
    m_resizeStartRect = item->rect();
    m_resizeStartCanvas = canvasPoint;

    switch (handle) {
    case OverlayItem::TopLeft:
    case OverlayItem::BottomRight:
        setCursor(Qt::SizeFDiagCursor);
        break;
    case OverlayItem::TopRight:
    case OverlayItem::BottomLeft:
        setCursor(Qt::SizeBDiagCursor);
        break;
    case OverlayItem::Top:
    case OverlayItem::Bottom:
        setCursor(Qt::SizeVerCursor);
        break;
    case OverlayItem::Left:
    case OverlayItem::Right:
        setCursor(Qt::SizeHorCursor);
        break;
    default:
        break;
    }
}

void CompositionView::updateResize(const QPointF &canvasPoint)
{
    if (!m_selected)
        return;

    QRectF rect = m_resizeStartRect;
    const QPointF delta = canvasPoint - m_resizeStartCanvas;

    const bool left = m_resizeHandle == OverlayItem::TopLeft
        || m_resizeHandle == OverlayItem::Left
        || m_resizeHandle == OverlayItem::BottomLeft;
    const bool right = m_resizeHandle == OverlayItem::TopRight
        || m_resizeHandle == OverlayItem::Right
        || m_resizeHandle == OverlayItem::BottomRight;
    const bool top = m_resizeHandle == OverlayItem::TopLeft
        || m_resizeHandle == OverlayItem::Top
        || m_resizeHandle == OverlayItem::TopRight;
    const bool bottom = m_resizeHandle == OverlayItem::BottomLeft
        || m_resizeHandle == OverlayItem::Bottom
        || m_resizeHandle == OverlayItem::BottomRight;

    if (left)
        rect.setLeft(qMin(rect.right() - kMinItemSize, rect.left() + delta.x()));
    if (right)
        rect.setRight(qMax(rect.left() + kMinItemSize, rect.right() + delta.x()));
    if (top)
        rect.setTop(qMin(rect.bottom() - kMinItemSize, rect.top() + delta.y()));
    if (bottom)
        rect.setBottom(qMax(rect.top() + kMinItemSize, rect.bottom() + delta.y()));

    m_selected->setRect(rect);
    update();
    emitGeometry();
}

void CompositionView::updateCursor(const QPointF &canvasPoint)
{
    if (m_selected && !m_selected->isLocked() && qAbs(m_selected->rotation()) < 0.01) {
        const qreal handleSize = 9.0 / qMax<qreal>(0.0001, viewScale());
        const OverlayItem::Handle handle = m_selected->handleAt(canvasPoint, handleSize);

        switch (handle) {
        case OverlayItem::TopLeft:
        case OverlayItem::BottomRight:
            setCursor(Qt::SizeFDiagCursor);
            return;
        case OverlayItem::TopRight:
        case OverlayItem::BottomLeft:
            setCursor(Qt::SizeBDiagCursor);
            return;
        case OverlayItem::Top:
        case OverlayItem::Bottom:
            setCursor(Qt::SizeVerCursor);
            return;
        case OverlayItem::Left:
        case OverlayItem::Right:
            setCursor(Qt::SizeHorCursor);
            return;
        default:
            break;
        }
    }

    setCursor(itemAt(canvasPoint) ? Qt::SizeAllCursor : Qt::ArrowCursor);
}

void CompositionView::emitGeometry()
{
    if (m_selected)
        emit itemGeometryChanged(m_selected);
}
