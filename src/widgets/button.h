#ifndef BUTTON_H
#define BUTTON_H

#include <QPushButton>
#include <QString>

/* Boton base de V-ACTA, con la misma convencion de iconos que RADIT:
   SetIcon("Nombre.svg") carga ":/icons/Nombre.svg". */

class Button : public QPushButton
{
    Q_OBJECT

public:
    explicit Button(QWidget *parent = nullptr);
    ~Button() override;

    void SetIcon(const QString &file);
};

#endif // BUTTON_H
