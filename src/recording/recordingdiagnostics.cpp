#include "recording/recordingdiagnostics.h"

#include <QDateTime>
#include <QtGlobal>

#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

RecordingDiagnostics::RecordingDiagnostics() = default;

RecordingDiagnostics::~RecordingDiagnostics()
{
    if (m_file.isOpen())
        m_file.close();
}

bool RecordingDiagnostics::start(const QString &path, const QString &header)
{
    if (m_file.isOpen())
        m_file.close();

    m_path = path;
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;

    m_stream.setDevice(&m_file);
    m_stream << "V-ACTA - registro de grabacion\n";
    m_stream << "Inicio: "
             << QDateTime::currentDateTime().toString(Qt::ISODateWithMs) << "\n";
    m_stream << header << "\n";
    m_stream.flush();

    m_resourceClock.start();
    m_lastCpu100ns = 0;
    return true;
}

RecordingDiagnostics::ResourceUsage RecordingDiagnostics::sampleResources()
{
    ResourceUsage usage;

#ifdef Q_OS_WIN
    FILETIME creationTime = {};
    FILETIME exitTime = {};
    FILETIME kernelTime = {};
    FILETIME userTime = {};

    if (GetProcessTimes(GetCurrentProcess(), &creationTime, &exitTime,
                        &kernelTime, &userTime)) {
        ULARGE_INTEGER kernel;
        ULARGE_INTEGER user;
        kernel.LowPart = kernelTime.dwLowDateTime;
        kernel.HighPart = kernelTime.dwHighDateTime;
        user.LowPart = userTime.dwLowDateTime;
        user.HighPart = userTime.dwHighDateTime;

        const qint64 total100ns = static_cast<qint64>(kernel.QuadPart + user.QuadPart);
        const qint64 wallUs = m_resourceClock.nsecsElapsed() / 1000;
        if (m_lastCpu100ns > 0 && wallUs > 0) {
            const qint64 delta100ns = total100ns - m_lastCpu100ns;
            // 100 ns = 0.1 us; el resultado es porcentaje de un nucleo.
            usage.cpuPercent = (delta100ns * 10.0)
                / static_cast<double>(wallUs);
        }
        m_lastCpu100ns = total100ns;
        m_resourceClock.restart();
    }

    PROCESS_MEMORY_COUNTERS counters = {};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        usage.workingSetMB = static_cast<qint64>(counters.WorkingSetSize / (1024 * 1024));
#endif

    return usage;
}

void RecordingDiagnostics::line(const QString &text)
{
    if (!m_file.isOpen())
        return;

    m_stream << QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"))
             << "  " << text << "\n";
    m_stream.flush();
}

void RecordingDiagnostics::finish(const QString &summary)
{
    if (!m_file.isOpen())
        return;

    line(summary);
    m_stream.flush();
    m_file.close();
}

QString RecordingDiagnostics::path() const
{
    return m_path;
}

bool RecordingDiagnostics::isOpen() const
{
    return m_file.isOpen();
}
