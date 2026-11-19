#ifndef VIDEOCONFIGURATIONSERVICE_H
#define VIDEOCONFIGURATIONSERVICE_H

#include "capture/videodeviceinfo.h"
#include "core/SettingsManager.h"

#include <QList>
#include <QSize>
#include <QString>

/* Relacion entre la senal de entrada de la camara y la salida de grabacion.

   No inventa capacidades: la entrada procede de VideoFormatInfo (DirectShow o
   Qt) y la salida de RecordingConfig. Solo calcula la configuracion efectiva,
   las conversiones necesarias y el aviso correspondiente. */

struct VideoOutputPlan
{
    QSize resolution;
    int fps = 0;
    bool resolutionConverted = false;
    bool frameRateConverted = false;
    bool upscale = false;
    bool matches = false;
    bool valid = false;

    QString entryText;
    QString outputText;
    QString statusText;
    QString warningText;
};

class VideoConfigurationService
{
public:
    static VideoFormatInfo recommendedInput(
        const QList<VideoFormatInfo> &available);

    static VideoOutputPlan plan(const VideoFormatInfo &input,
                                const RecordingConfig &recording,
                                const QSize &canvasSize);

    static VideoFormatInfo savedInputFormat(const QString &devicePath);

    static QString qualityDescription(const QString &codec,
                                      const QString &quality);
    static QString fpsText(int fps);
};

#endif // VIDEOCONFIGURATIONSERVICE_H
