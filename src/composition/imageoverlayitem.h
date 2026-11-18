#ifndef IMAGEOVERLAYITEM_H
#define IMAGEOVERLAYITEM_H

#include "composition/overlayitem.h"

#include <QImage>
#include <QRectF>
#include <QString>

/* Imagen o grafico de la composicion (PNG, JPG, SVG).
   Permite posicion, tamano, rotacion, opacidad, proporcion y recorte. */

class ImageOverlayItem : public OverlayItem
{
public:
    ImageOverlayItem();
    ~ImageOverlayItem() override;

    bool load(const QString &path, QString *error = nullptr);

    QString sourcePath() const;
    QImage image() const;

    bool keepAspect() const;
    void setKeepAspect(bool keepAspect);

    QRectF crop() const;
    void setCrop(const QRectF &normalizedCrop);

    QSizeF defaultSize() const override;
    void paint(QPainter *painter) const override;
    ImageOverlayItem *clone() const override;

private:
    QImage m_image;
    QString m_sourcePath;
    bool m_keepAspect = true;
    QRectF m_crop = QRectF(0, 0, 1, 1);
};

#endif // IMAGEOVERLAYITEM_H
