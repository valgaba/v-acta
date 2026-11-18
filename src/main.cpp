#include "mainwindow.h"
#include "core/SettingsManager.h"
#include "core/ThemeLoader.h"

#include <QApplication>
#include <QByteArray>
#include <QDebug>
#include <QIcon>
#include <QString>

#ifndef VACTA_VERSION
#define VACTA_VERSION "0.1.0"
#endif

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
    // Media Foundation es el backend mas fiable para camaras en Windows.
    // Se respeta QT_MEDIA_BACKEND si el usuario lo define.
    if (qEnvironmentVariableIsEmpty("QT_MEDIA_BACKEND"))
        qputenv("QT_MEDIA_BACKEND", QByteArrayLiteral("windows"));
#endif

    QApplication app(argc, argv);

    QCoreApplication::setApplicationName(QStringLiteral("V-ACTA"));
    QCoreApplication::setApplicationVersion(QStringLiteral(VACTA_VERSION));
    QCoreApplication::setOrganizationName(QStringLiteral("Victor Algaba"));
    QApplication::setApplicationDisplayName(QStringLiteral("V-ACTA"));

    ThemeLoader::apply(app);
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/v-acta.ico")));

    QString settingsError;
    if (!SettingsManager::instance().load(&settingsError))
        qWarning() << "V-ACTA: no se pudo leer config.json:" << settingsError;

    MainWindow window;
    window.showMaximized();

    return app.exec();
}
