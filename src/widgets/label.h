#ifndef LABEL_H
#define LABEL_H

#include <QLabel>
#include <QString>

/* Etiqueta base de V-ACTA. El aspecto lo define la hoja de estilos. */

class Label : public QLabel
{
    Q_OBJECT

public:
    explicit Label(QWidget *parent = nullptr);
    explicit Label(const QString &text, QWidget *parent = nullptr);
    ~Label() override;
};

#endif // LABEL_H
