#ifndef CLOCKOVERLAYITEM_H
#define CLOCKOVERLAYITEM_H

#include "composition/textoverlayitem.h"

#include <QString>

/* Reloj de la composicion: reutiliza el dibujo de texto y actualiza la hora
   del sistema con el temporizador de la vista de composicion. Cada reloj
   conserva su propio formato de fecha y hora. */

class ClockOverlayItem : public TextOverlayItem
{
public:
    ClockOverlayItem();
    ~ClockOverlayItem() override;

    QString format() const;
    void setFormat(const QString &format);

    void refreshTime();

    QSizeF defaultSize() const override;
    ClockOverlayItem *clone() const override;

private:
    QString m_format = QStringLiteral("HH:mm:ss");
};

#endif // CLOCKOVERLAYITEM_H
