#ifndef CPUUSAGE_H
#define CPUUSAGE_H

#include <QtGlobal>

/* Uso total de CPU del sistema, en porcentaje 0-100. La primera llamada
   devuelve -1 para indicar que aun no hay una muestra anterior. */

class CpuUsageMonitor
{
public:
    double sample();

private:
    bool m_hasPrevious = false;
    quint64 m_previousIdle = 0;
    quint64 m_previousKernel = 0;
    quint64 m_previousUser = 0;
};

#endif // CPUUSAGE_H
