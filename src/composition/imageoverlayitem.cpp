#include "composition/imageoverlayitem.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QPainter>
#include <QSvgRenderer>

ImageOverlayItem::ImageOverlayItem() : OverlayItem(Type::Image)
{
    m_name = QStringLiteral("Imagen");
}

ImageOverlayItem::~ImageOverlayItem() = default;

bool ImageOverlayItem::load(const QString &path, QString *error)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (error)
            *error = QCoreApplication::translate(
                "ImageOverlayItem", "No se encontró la imagen: %1").arg(path);
        return false;
    }

    QImage image;

    if (info.suffix().compare(QStringLiteral("svg"), Qt::CaseInsensitive) == 0) {
        QSvgRenderer renderer(path);
        if (!renderer.isValid()) {
            if (error)
                *error = QCoreApplication::translate(
                    "ImageOverlayItem", "No se pudo leer el SVG: %1").arg(path);
            return false;
        }

        QSize size = renderer.defaultSize();
        if (size.isEmpty())
            size = QSize(512, 512);
        if (size.width() > 2048 || size.height() > 2048)
            size.scale(2048, 2048, Qt::KeepAspectRatio);

        image = QImage(size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter);
        painter.end();
    } else {
        image = QImage(path);
        if (image.isNull()) {
            if (error)
                *error = QCoreApplication::translate(
                    "ImageOverlayItem", "No se pudo cargar la imagen: %1").arg(path);
            return false;
        }

        if (image.width() > 4096 || image.height() > 4096)
            image = image.scaled(4096, 4096, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    m_image = image;
    m_sourcePath = path;
    m_crop = QRectF(0, 0, 1, 1);
    return true;
}

QString ImageOverlayItem::sourcePath() const
{
    return m_sourcePath;
}

QImage ImageOverlayItem::image() const
{
    return m_image;
}

bool ImageOverlayItem::keepAspect() const
{
    return m_keepAspect;
}

void ImageOverlayItem::setKeepAspect(bool keepAspect)
{
    m_keepAspect = keepAspect;
}

QRectF ImageOverlayItem::crop() const
{
    return m_crop;
}

void ImageOverlayItem::setCrop(const QRectF &normalizedCrop)
{
    QRectF crop = normalizedCrop.normalized();
    crop.setLeft(qBound<qreal>(0.0, crop.left(), 0.99));
    crop.setTop(qBound<qreal>(0.0, crop.top(), 0.99));
    crop.setWidth(qBound<qreal>(0.01, crop.width(), 1.0 - crop.left()));
    crop.setHeight(qBound<qreal>(0.01, crop.height(), 1.0 - crop.top()));
    m_crop = crop;
}

QSizeF ImageOverlayItem::defaultSize() const
{
    if (m_image.isNull())
        return QSizeF(320, 180);

    QSizeF size(m_image.width(), m_image.height());
    size.scale(QSizeF(640, 360), Qt::KeepAspectRatio);
    return size;
}

void ImageOverlayItem::paint(QPainter *painter) const
{
    if (m_image.isNull())
        return;

    beginPaint(painter);

    QRectF source(m_crop.x() * m_image.width(),
                  m_crop.y() * m_image.height(),
                  m_crop.width() * m_image.width(),
                  m_crop.height() * m_image.height());

    QRectF target = m_rect;

    if (m_keepAspect && source.width() > 0 && source.height() > 0) {
        QSizeF scaled = source.size().scaled(m_rect.size(), Qt::KeepAspectRatio);
        target = QRectF(m_rect.center().x() - scaled.width() / 2.0,
                        m_rect.center().y() - scaled.height() / 2.0,
                        scaled.width(), scaled.height());
    }

    painter->drawImage(target, m_image, source);

    endPaint(painter);
}

ImageOverlayItem *ImageOverlayItem::clone() const
{
    return new ImageOverlayItem(*this);
}
