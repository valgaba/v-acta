#ifndef PROCESSWAITER_H
#define PROCESSWAITER_H

#include <QEventLoop>
#include <QProcess>
#include <QTimer>

/* Espera a que un proceso termine manteniendo vivo el bucle de eventos.

   Cerrar una grabacion larga puede tardar minutos: FFmpeg debe escribir el
   indice del MP4 y despues unir el audio. Una espera bloqueante deja la
   ventana principal sin responder y Windows puede ofrecer cerrar la
   aplicacion, con la consiguiente perdida de la grabacion. Procesar eventos
   durante la espera mantiene la interfaz dibujada y permite mostrar el aviso
   de "finalizando". */

namespace ProcessWait {

inline bool waitForFinished(QProcess *process, int timeoutMs, bool *timedOut)
{
    if (timedOut)
        *timedOut = false;

    if (!process || process->state() == QProcess::NotRunning)
        return true;

    bool done = false;
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);

    QObject::connect(process, &QProcess::finished, &loop,
                     [&done, &loop](int, QProcess::ExitStatus) {
                         done = true;
                         loop.quit();
                     });
    QObject::connect(process, &QProcess::errorOccurred, &loop,
                     [&loop](QProcess::ProcessError error) {
                         // Un proceso que no llega a arrancar no emite finished.
                         if (error == QProcess::FailedToStart)
                             loop.quit();
                     });
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);

    timer.start(qMax(1, timeoutMs));
    loop.exec();

    if (timer.isActive())
        timer.stop();

    if (done)
        return true;

    if (process->state() != QProcess::NotRunning) {
        if (timedOut)
            *timedOut = true;
        process->kill();
        process->waitForFinished(3000);
        return false;
    }

    return true;
}

} // namespace ProcessWait

#endif // PROCESSWAITER_H
