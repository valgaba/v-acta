#ifndef THEMELOADER_H
#define THEMELOADER_H

#include <QString>

class QApplication;

/* Carga la hoja de estilos externa de V-ACTA (v-acta.qss).

   A diferencia de RADIT, que la abre desde el directorio de trabajo, aqui se
   busca primero junto al ejecutable para que el resultado no dependa de como
   se lance la aplicacion. */

class ThemeLoader
{
public:
    static QString loadStyleSheet(const QString &fileName = QStringLiteral("v-acta.qss"));
    static bool apply(QApplication &app, const QString &fileName = QStringLiteral("v-acta.qss"));
};

#endif // THEMELOADER_H
