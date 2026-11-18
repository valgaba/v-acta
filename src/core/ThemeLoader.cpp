#include "core/ThemeLoader.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStringList>
#include <QDebug>

QString ThemeLoader::loadStyleSheet(const QString &fileName)
{
    const QString appDir = QCoreApplication::applicationDirPath();

    const QStringList candidates = {
        QDir(appDir).filePath(fileName),
        QDir::current().filePath(fileName),
        QDir(appDir).filePath(QStringLiteral("../") + fileName)
    };

    for (const QString &path : candidates) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;

        const QString styleSheet = QString::fromUtf8(file.readAll());
        file.close();

        if (!styleSheet.trimmed().isEmpty())
            return styleSheet;
    }

    qWarning() << "V-ACTA: no se encontro la hoja de estilos" << fileName;
    return QString();
}

bool ThemeLoader::apply(QApplication &app, const QString &fileName)
{
    const QString styleSheet = loadStyleSheet(fileName);
    if (styleSheet.isEmpty())
        return false;

    app.setStyleSheet(styleSheet);
    return true;
}
