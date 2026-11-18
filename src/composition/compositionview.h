#ifndef COMPOSITIONVIEW_H
#define COMPOSITIONVIEW_H

#include "composition/overlayitem.h"

#include <QImage>
#include <QList>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QTransform>
#include <QWidget>

class QContextMenuEvent;
class QPainter;
class QTimer;
class TextOverlayItem;
class ImageOverlayItem;
class ClockOverlayItem;

/* Lienzo de composicion: dibuja el video, los elementos superpuestos y los
   tiradores de seleccion. Trabaja en coordenadas de lienzo (1920x1080 por
   defecto), de modo que la previsualizacion y la grabacion comparten la misma
   geometria. */

class CompositionView : public QWidget
{
    Q_OBJECT

public:
    explicit CompositionView(QWidget *parent = nullptr);
    ~CompositionView() override;

    void setVideoImage(const QImage &image);
    void clearVideo();
    void setVideoEnabled(bool enabled);
    bool isVideoEnabled() const;
    void setPlaceholder(const QString &text);

    void setCanvasSize(const QSize &size);
    QSize canvasSize() const;

    QList<OverlayItem *> items() const;
    OverlayItem *selectedItem() const;
    void selectItem(OverlayItem *item);

    TextOverlayItem *addText(const QString &text = QString());
    ImageOverlayItem *addImage(const QString &path, QString *error = nullptr);
    ClockOverlayItem *addClock();
    void refreshClocks();

    void removeItem(OverlayItem *item);
    void removeSelected();
    void duplicateItem(OverlayItem *item);
    void duplicateSelected();
    void raiseItem(OverlayItem *item);
    void lowerItem(OverlayItem *item);
    void centerItem(OverlayItem *item);

    void updateItem(OverlayItem *item);
    void notifyItemChanged(OverlayItem *item);
    void renameItem(OverlayItem *item, const QString &name);
    void setItemVisible(OverlayItem *item, bool visible);
    void setItemLocked(OverlayItem *item, bool locked);

    QImage renderFrame(const QSize &size = QSize()) const;

signals:
    void selectionChanged(OverlayItem *item);
    void itemsChanged();
    void itemGeometryChanged(OverlayItem *item);
    void itemAppearanceChanged(OverlayItem *item);
    void itemNameChanged(OverlayItem *item);
    void textEditRequested(TextOverlayItem *item);
    void contextMenuRequested(const QPoint &globalPosition);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QRectF canvasTargetRect() const;
    QTransform canvasTransform() const;
    qreal viewScale() const;
    QPointF toCanvas(const QPoint &position) const;
    OverlayItem *itemAt(const QPointF &canvasPoint) const;

    void drawVideo(QPainter *painter, const QRectF &target) const;
    void drawItems(QPainter *painter) const;
    void drawSelection(QPainter *painter) const;

    void beginResize(OverlayItem *item, OverlayItem::Handle handle,
                     const QPointF &canvasPoint);
    void updateResize(const QPointF &canvasPoint);
    void updateCursor(const QPointF &canvasPoint);
    void addItemInternal(OverlayItem *item);
    void emitGeometry();

    QImage m_video;
    QSize m_canvasSize;
    QList<OverlayItem *> m_items;
    OverlayItem *m_selected = nullptr;
    QTimer *m_clockTimer = nullptr;
    QString m_placeholderText;
    bool m_videoEnabled = true;

    bool m_moving = false;
    bool m_resizing = false;
    QPointF m_moveOffset;
    OverlayItem::Handle m_resizeHandle = OverlayItem::NoHandle;
    QRectF m_resizeStartRect;
    QPointF m_resizeStartCanvas;

    int m_textCount = 0;
    int m_imageCount = 0;
    int m_clockCount = 0;
};

#endif // COMPOSITIONVIEW_H
