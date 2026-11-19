#include "core/cpuusage.h"

#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
quint64 fileTimeValue(const FILETIME &time)
{
    ULARGE_INTEGER value;
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return value.QuadPart;
}
#endif

} // namespace

double CpuUsageMonitor::sample()
{
#ifdef Q_OS_WIN
    FILETIME idleTime = {};
    FILETIME kernelTime = {};
    FILETIME userTime = {};

    if (!GetSystemTimes(&idleTime, &kernelTime, &userTime))
        return -1.0;

    const quint64 idle = fileTimeValue(idleTime);
    const quint64 kernel = fileTimeValue(kernelTime);
    const quint64 user = fileTimeValue(userTime);

    if (!m_hasPrevious) {
        m_previousIdle = idle;
        m_previousKernel = kernel;
        m_previousUser = user;
        m_hasPrevious = true;
        return -1.0;
    }

    const quint64 idleDelta = idle - m_previousIdle;
    const quint64 kernelDelta = kernel - m_previousKernel;
    const quint64 userDelta = user - m_previousUser;

    m_previousIdle = idle;
    m_previousKernel = kernel;
    m_previousUser = user;

    const quint64 total = kernelDelta + userDelta;
    if (total == 0)
        return -1.0;

    const double usage = 100.0
        * (1.0 - static_cast<double>(idleDelta) / static_cast<double>(total));
    return std::clamp(usage, 0.0, 100.0);
#else
    m_hasPrevious = true;
    return -1.0;
#endif
}
