#ifndef RECORDINGRECOVERY_H
#define RECORDINGRECOVERY_H

#include <QList>
#include <QString>

/* Deteccion y recuperacion de grabaciones interrumpidas.

   Mientras se graba, el video se escribe en Matroska y el audio en WAV, ambos
   como archivos ocultos junto al destino. Si la aplicacion termina sin cerrar
   la sesion, esos temporales quedan en disco y se pueden unir de nuevo sin
   recodificar la imagen. */

struct InterruptedRecording
{
    QString baseName;
    QString videoPath;
    QString audioPath;   // Puede estar vacio si no habia audio.
    qint64 modifiedMs = 0;
};

class RecordingRecovery
{
public:
    /* Busca parejas video/audio sin archivo final en la carpeta indicada.
       Ignora los temporales modificados en los ultimos segundos, que
       pertenecen a una grabacion en curso. */
    static QList<InterruptedRecording> scan(const QString &directory);

    /* Une video y audio en el formato pedido copiando el flujo de video.
       Devuelve la ruta final en outputPath. */
    static bool recover(const InterruptedRecording &item,
                        const QString &ffmpegPath,
                        const QString &format,
                        QString *outputPath,
                        QString *error);
};

#endif // RECORDINGRECOVERY_H
