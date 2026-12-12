#include "recording/audiorecorder.h"

#include <QAudio>
#include <QAudioDevice>
#include <QAudioSource>
#include <QDataStream>
#include <QDateTime>
#include <QIODevice>
#include <QMediaDevices>
#include <QTimer>
#include <QtGlobal>

#include <algorithm>
#include <cmath>

namespace {

float peakToDecibels(float peak)
{
    if (!(peak > 0.0f))
        return -120.0f;

    const float decibels = 20.0f * std::log10(peak);
    return std::max(-120.0f, decibels);
}

} // namespace

AudioRecorder::AudioRecorder(QObject *parent) : QObject(parent) {}

AudioRecorder::~AudioRecorder()
{
    stopMonitor();
}

bool AudioRecorder::startMonitor(const QString &deviceId, int sampleRate, int channels,
                                 int volume, QString *error)
{
    stopMonitor();

    QAudioDevice device;
    const QList<QAudioDevice> devices = QMediaDevices::audioInputs();
    for (const QAudioDevice &candidate : devices) {
        if (QString::fromUtf8(candidate.id()) == deviceId) {
            device = candidate;
            break;
        }
    }

    if (device.isNull()) {
        if (error)
            *error = tr("No se encontró la entrada de audio seleccionada.");
        return false;
    }

    QAudioFormat format;
    format.setChannelCount(channels > 0 ? channels : 2);

    const QList<int> rates = { sampleRate, 48000, 44100 };
    bool supported = false;

    for (int rate : rates) {
        format.setSampleRate(rate);
        format.setSampleFormat(QAudioFormat::Int16);
        if (device.isFormatSupported(format)) {
            supported = true;
            break;
        }
    }

    if (!supported && device.supportedSampleFormats().contains(QAudioFormat::Float)) {
        format.setSampleFormat(QAudioFormat::Float);
        for (int rate : rates) {
            format.setSampleRate(rate);
            if (device.isFormatSupported(format)) {
                supported = true;
                break;
            }
        }
    }

    if (!supported) {
        if (error)
            *error = tr("La entrada de audio no admite el formato solicitado.");
        return false;
    }

    m_format = format;
    m_volume = qBound(0, volume, 100);
    m_dataBytes = 0;
    m_recording = false;
    m_paused = false;

    m_source = new QAudioSource(device, m_format, this);
    m_source->setBufferSize(m_format.bytesForDuration(100000));
    m_io = m_source->start();

    if (!m_io || m_source->error() != QAudio::NoError) {
        if (error)
            *error = tr("No se pudo iniciar la monitorización de audio.");
        m_source->stop();
        delete m_source;
        m_source = nullptr;
        m_io = nullptr;
        return false;
    }

    connect(m_io, &QIODevice::readyRead, this, &AudioRecorder::readData);
    connect(m_source, &QAudioSource::stateChanged, this, [this](QAudio::State state) {
        if (!m_monitoring || !m_source)
            return;
        if (state == QAudio::StoppedState && m_source->error() != QAudio::NoError)
            emit errorOccurred(tr("La captura de audio se detuvo por un error del dispositivo."));
    });
    m_monitoring = true;
    emit levelsChanged(-120.0f, -120.0f);
    return true;
}

void AudioRecorder::stopMonitor()
{
    if (m_recording)
        stopRecording();

    m_monitoring = false;

    if (m_source) {
        m_source->stop();
        if (m_io)
            disconnect(m_io, nullptr, this, nullptr);
        delete m_source;
        m_source = nullptr;
        m_io = nullptr;
    }

    emit levelsChanged(-120.0f, -120.0f);
}

bool AudioRecorder::isMonitoring() const
{
    return m_monitoring;
}

bool AudioRecorder::startRecording(const QString &wavPath, QString *error)
{
    if (!m_monitoring) {
        if (error)
            *error = tr("La entrada de audio no está activa.");
        return false;
    }

    if (m_recording)
        stopRecording();

    m_dataBytes = 0;
    m_paused = false;

    // La fuente ya estaba monitorizando: se descarta el audio anterior al
    // inicio para no escribir en el WAV muestras previas a la grabacion.
    if (m_io)
        m_io->readAll();

    m_file.setFileName(wavPath);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = tr("No se pudo crear el archivo de audio temporal.");
        return false;
    }

    writeHeader();
    if (m_file.error() != QFileDevice::NoError) {
        m_file.close();
        if (error)
            *error = tr("No se pudo escribir la cabecera del archivo de audio temporal.");
        return false;
    }

    m_recording = true;

    // Si la aplicacion se interrumpe, el WAV debe seguir siendo utilizable:
    // cada segundo se reescriben los tamanos de la cabecera.
    if (!m_headerTimer) {
        m_headerTimer = new QTimer(this);
        m_headerTimer->setInterval(1000);
        connect(m_headerTimer, &QTimer::timeout, this,
                &AudioRecorder::updateHeaderSizes);
    }
    m_headerTimer->start();

    return true;
}

void AudioRecorder::stopRecording()
{
    if (!m_recording)
        return;

    // Drenar el ultimo bloque pendiente antes de cerrar el WAV.
    if (m_io) {
        while (m_io->bytesAvailable() > 0)
            readData();
    }

    m_recording = false;
    m_paused = false;

    if (m_headerTimer)
        m_headerTimer->stop();

    finalize();
}

void AudioRecorder::pauseRecording()
{
    if (m_recording)
        m_paused = true;
}

void AudioRecorder::resumeRecording()
{
    if (m_recording)
        m_paused = false;
}

bool AudioRecorder::isRecording() const
{
    return m_recording;
}

void AudioRecorder::setVolume(int volume)
{
    m_volume = qBound(0, volume, 100);
}

bool AudioRecorder::hasData() const
{
    return m_dataBytes.load() > 0;
}

qint64 AudioRecorder::dataBytes() const
{
    return m_dataBytes.load();
}

qint64 AudioRecorder::durationMs() const
{
    const int channelCount = qMax(1, m_format.channelCount());
    const int bytesPerSample = m_format.sampleFormat() == QAudioFormat::Float ? 4 : 2;
    const int blockAlign = channelCount * bytesPerSample;
    const int rate = m_format.sampleRate();

    if (blockAlign <= 0 || rate <= 0)
        return 0;

    return (m_dataBytes.load() * 1000)
        / (static_cast<qint64>(blockAlign) * rate);
}

int AudioRecorder::sampleRate() const
{
    return m_format.sampleRate();
}

int AudioRecorder::channels() const
{
    return m_format.channelCount();
}

QString AudioRecorder::sampleFormatName() const
{
    if (m_format.sampleFormat() == QAudioFormat::Float)
        return QStringLiteral("float32");
    if (m_format.sampleFormat() == QAudioFormat::Int16)
        return QStringLiteral("int16");
    return QStringLiteral("desconocido");
}

void AudioRecorder::readData()
{
    if (!m_io || !m_monitoring)
        return;

    QByteArray data = m_io->readAll();
    if (data.isEmpty())
        return;

    if (m_volume != 100)
        applyVolume(data);

    const int channels = qMax(1, m_format.channelCount());
    float peakLeft = 0.0f;
    float peakRight = 0.0f;

    if (m_format.sampleFormat() == QAudioFormat::Float) {
        const auto *samples = reinterpret_cast<const float *>(data.constData());
        const int total = data.size() / static_cast<int>(sizeof(float));
        const int frames = total / channels;

        for (int frame = 0; frame < frames; ++frame) {
            const int base = frame * channels;
            peakLeft = std::max(peakLeft, std::abs(samples[base]));
            if (channels > 1)
                peakRight = std::max(peakRight, std::abs(samples[base + 1]));
        }
    } else {
        const auto *samples = reinterpret_cast<const qint16 *>(data.constData());
        const int total = data.size() / static_cast<int>(sizeof(qint16));
        const int frames = total / channels;

        for (int frame = 0; frame < frames; ++frame) {
            const int base = frame * channels;
            peakLeft = std::max(peakLeft,
                                std::abs(samples[base]) / 32768.0f);
            if (channels > 1) {
                peakRight = std::max(peakRight,
                                     std::abs(samples[base + 1]) / 32768.0f);
            }
        }
    }

    if (channels == 1)
        peakRight = peakLeft;

    emit levelsChanged(peakToDecibels(peakLeft), peakToDecibels(peakRight));

    if (!m_recording || m_paused)
        return;

    if (m_file.write(data) != data.size()) {
        emit errorOccurred(tr("No se pudo escribir el audio de la grabación."));
        return;
    }

    if (m_dataBytes.load() == 0)
        emit firstSampleWritten(QDateTime::currentMSecsSinceEpoch());

    m_dataBytes.fetch_add(data.size());
}

void AudioRecorder::applyVolume(QByteArray &data) const
{
    const qreal factor = m_volume / 100.0;

    if (m_format.sampleFormat() == QAudioFormat::Float) {
        auto *samples = reinterpret_cast<float *>(data.data());
        const int count = data.size() / static_cast<int>(sizeof(float));
        for (int index = 0; index < count; ++index)
            samples[index] = static_cast<float>(samples[index] * factor);
        return;
    }

    auto *samples = reinterpret_cast<qint16 *>(data.data());
    const int count = data.size() / static_cast<int>(sizeof(qint16));
    for (int index = 0; index < count; ++index) {
        const int value = qRound(samples[index] * factor);
        samples[index] = static_cast<qint16>(qBound(-32768, value, 32767));
    }
}

void AudioRecorder::writeHeader()
{
    const bool isFloat = m_format.sampleFormat() == QAudioFormat::Float;
    const int bitsPerSample = isFloat ? 32 : 16;
    const int bytesPerSample = bitsPerSample / 8;
    const int channelCount = m_format.channelCount();
    const int blockAlign = channelCount * bytesPerSample;
    const int byteRate = m_format.sampleRate() * blockAlign;

    QByteArray header;
    QDataStream stream(&header, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);

    stream.writeRawData("RIFF", 4);
    stream << quint32(36);
    stream.writeRawData("WAVE", 4);
    stream.writeRawData("fmt ", 4);
    stream << quint32(16);
    stream << quint16(isFloat ? 3 : 1);
    stream << quint16(channelCount);
    stream << quint32(m_format.sampleRate());
    stream << quint32(byteRate);
    stream << quint16(blockAlign);
    stream << quint16(bitsPerSample);
    stream.writeRawData("data", 4);
    stream << quint32(0);

    m_file.write(header);
}

void AudioRecorder::updateHeaderSizes()
{
    if (!m_recording || !m_file.isOpen())
        return;

    const qint64 dataSize = m_dataBytes.load();
    if (dataSize <= 0 || dataSize > static_cast<qint64>(0xFFFFFFFFu - 36u))
        return;

    m_file.flush();

    QDataStream stream(&m_file);
    stream.setByteOrder(QDataStream::LittleEndian);

    m_file.seek(4);
    stream << quint32(36 + dataSize);

    m_file.seek(40);
    stream << dataSize;

    m_file.flush();

    // La escritura continua al final del archivo.
    m_file.seek(m_file.size());
}

void AudioRecorder::finalize()
{
    if (!m_file.isOpen())
        return;

    if (m_dataBytes.load() > static_cast<qint64>(0xFFFFFFFFu - 36u)) {
        emit errorOccurred(tr("El audio supera el tamaño máximo de un WAV de 32 bits."));
        m_file.close();
        return;
    }

    const quint32 dataSize = static_cast<quint32>(m_dataBytes.load());

    QDataStream stream(&m_file);
    stream.setByteOrder(QDataStream::LittleEndian);

    m_file.flush();
    m_file.seek(4);
    stream << quint32(36 + dataSize);

    m_file.seek(40);
    stream << dataSize;
    m_file.flush();

    if (m_file.error() != QFileDevice::NoError) {
        emit errorOccurred(tr("No se pudo finalizar el archivo de audio temporal."));
    }

    m_file.close();
}
