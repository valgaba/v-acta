#ifndef FFMPEGENCODER_H
#define FFMPEGENCODER_H

#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>

class QProcess;

/* Codificador de video basado en un proceso FFmpeg.

   Recibe fotogramas ya compuestos por CompositionView, los convierte a BGRA y
   los escribe en la entrada estandar de FFmpeg como rawvideo. El proceso se
   ejecuta de forma asincrona. */

class FfmpegEncoder : public QObject
{
    Q_OBJECT

public:
    explicit FfmpegEncoder(QObject *parent = nullptr);
    ~FfmpegEncoder() override;

    bool start(const QString &ffmpegPath, const QString &outputPath,
               const QSize &size, int fps, const QString &format,
               const QString &codec, const QString &quality, QString *error);

    bool writeFrame(const QImage &image);
    bool finish(QString *error);
    void abort();

    bool isRunning() const;
    qint64 droppedFrames() const;
    qint64 bytesToWrite() const;
    qint64 backpressureWaits() const;

signals:
    void frameDropped(qint64 total);

private:
    static QStringList buildArguments(const QString &outputPath, const QSize &size,
                                      int fps, const QString &format,
                                      const QString &codec, const QString &quality);
    bool writeBuffer(const char *data, qint64 size);

    QProcess *m_process = nullptr;
    QSize m_size;
    int m_fps = 30;
    qint64 m_dropped = 0;
    qint64 m_backpressureWaits = 0;
    QImage m_convertedFrame;
    qint64 m_convertedKey = 0;
    QString m_stderrLog;
};

#endif // FFMPEGENCODER_H
