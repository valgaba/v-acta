#ifndef RECORDINGDIAGNOSTICS_H
#define RECORDINGDIAGNOSTICS_H

#include <QElapsedTimer>
#include <QFile>
#include <QString>
#include <QTextStream>

/* Registro tecnico de una sesion de grabacion.

   Escribe un archivo de texto junto al video con los datos necesarios para
   diagnosticar duracion, fotogramas y audio. No se muestra en la interfaz. */

class RecordingDiagnostics
{
public:
    struct ResourceUsage
    {
        double cpuPercent = 0.0;
        qint64 workingSetMB = 0;
    };

    RecordingDiagnostics();
    ~RecordingDiagnostics();

    bool start(const QString &path, const QString &header);
    void line(const QString &text);
    void finish(const QString &summary);
    ResourceUsage sampleResources();

    QString path() const;
    bool isOpen() const;

private:
    QFile m_file;
    QTextStream m_stream;
    QString m_path;
    QElapsedTimer m_resourceClock;
    qint64 m_lastCpu100ns = 0;
};

#endif // RECORDINGDIAGNOSTICS_H
