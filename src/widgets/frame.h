#ifndef FRAME_H
#define FRAME_H

#include <QFrame>
#include <QString>

/* Panel base de V-ACTA.
   Conserva el nombre de clase "Frame" para que la hoja de estilos de RADIT
   siga aplicandose igual que en el proyecto de referencia. */

class Frame : public QFrame
{
    Q_OBJECT

public:
    explicit Frame(QWidget *parent = nullptr);
    ~Frame() override;
};

#endif // FRAME_H
