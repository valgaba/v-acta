/*
 * V-ACTA - sonda de capacidades DirectShow
 *
 * Herramienta independiente de solo lectura. Enumera camaras/capturadoras,
 * formatos (IAMStreamConfig), controles (IAMVideoProcAmp/IAMCameraControl) y
 * paginas de propiedades del fabricante. No aplica ningun cambio ni deja el
 * dispositivo abierto.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <dshow.h>
#include <ocidl.h>
#include <oleauto.h>
#include <strmif.h>
#include <uuids.h>

#include <QCoreApplication>
#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStringList>
#include <QSysInfo>
#include <QTextStream>

#include <cstdio>

namespace {

const GUID kMediaSubtypeH264 = {
    0x34363248, 0x0000, 0x0010,
    {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}
};

const GUID kMediaSubtypeI420 = {
    0x30323449, 0x0000, 0x0010,
    {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}
};

template <typename T>
void release(T *&pointer)
{
    if (pointer) {
        pointer->Release();
        pointer = nullptr;
    }
}

QString hresultText(HRESULT result)
{
    return QStringLiteral("0x%1")
        .arg(static_cast<quint32>(result), 8, 16, QLatin1Char('0'));
}

QString guidText(const GUID &guid)
{
    wchar_t buffer[64] = {};
    if (StringFromGUID2(guid, buffer, 64) <= 0)
        return QStringLiteral("desconocido");
    return QString::fromWCharArray(buffer);
}

QString subtypeName(const GUID &subtype)
{
    if (IsEqualGUID(subtype, MEDIASUBTYPE_MJPG))
        return QStringLiteral("MJPEG");
    if (IsEqualGUID(subtype, MEDIASUBTYPE_YUY2))
        return QStringLiteral("YUY2");
    if (IsEqualGUID(subtype, MEDIASUBTYPE_UYVY))
        return QStringLiteral("UYVY");
    if (IsEqualGUID(subtype, MEDIASUBTYPE_NV12))
        return QStringLiteral("NV12");
    if (IsEqualGUID(subtype, MEDIASUBTYPE_RGB24))
        return QStringLiteral("RGB24");
    if (IsEqualGUID(subtype, MEDIASUBTYPE_RGB32))
        return QStringLiteral("RGB32");
    if (IsEqualGUID(subtype, MEDIASUBTYPE_YV12))
        return QStringLiteral("YV12");
    if (IsEqualGUID(subtype, kMediaSubtypeH264))
        return QStringLiteral("H264");
    if (IsEqualGUID(subtype, kMediaSubtypeI420))
        return QStringLiteral("I420");
    return guidText(subtype);
}

QString readProperty(IPropertyBag *bag, const wchar_t *name)
{
    if (!bag)
        return QString();

    VARIANT value;
    VariantInit(&value);

    QString result;
    if (SUCCEEDED(bag->Read(name, &value, nullptr)) && value.vt == VT_BSTR)
        result = QString::fromWCharArray(value.bstrVal);

    VariantClear(&value);
    return result;
}

QJsonObject formatObject(const AM_MEDIA_TYPE &mediaType)
{
    QJsonObject object;

    if (mediaType.formattype != FORMAT_VideoInfo || !mediaType.pbFormat)
        return object;

    const auto *videoInfo = reinterpret_cast<const VIDEOINFOHEADER *>(mediaType.pbFormat);
    if (!videoInfo)
        return object;

    const int width = static_cast<int>(videoInfo->bmiHeader.biWidth);
    const int height = qAbs(static_cast<int>(videoInfo->bmiHeader.biHeight));
    const qint64 averageFrameTime = static_cast<qint64>(videoInfo->AvgTimePerFrame);
    const double fps = averageFrameTime > 0
        ? 10000000.0 / static_cast<double>(averageFrameTime)
        : 0.0;

    if (width <= 0 || height <= 0)
        return object;

    object.insert(QStringLiteral("width"), width);
    object.insert(QStringLiteral("height"), height);
    object.insert(QStringLiteral("fps"), QString::number(fps, 'f', 3));
    object.insert(QStringLiteral("pixelFormat"), subtypeName(mediaType.subtype));
    object.insert(QStringLiteral("subtypeGuid"), guidText(mediaType.subtype));
    object.insert(QStringLiteral("bitCount"),
                  static_cast<int>(videoInfo->bmiHeader.biBitCount));
    object.insert(QStringLiteral("avgTimePerFrame"), static_cast<double>(averageFrameTime));
    return object;
}

QJsonArray formatsForFilter(IBaseFilter *filter, QStringList *errors)
{
    QJsonArray formats;
    QSet<QString> seen;

    IEnumPins *pins = nullptr;
    if (FAILED(filter->EnumPins(&pins)) || !pins) {
        errors->append(QStringLiteral("No se pudieron enumerar los pins."));
        return formats;
    }

    IPin *pin = nullptr;
    while (pins->Next(1, &pin, nullptr) == S_OK) {
        PIN_DIRECTION direction = PINDIR_INPUT;
        if (FAILED(pin->QueryDirection(&direction)) || direction != PINDIR_OUTPUT) {
            release(pin);
            continue;
        }

        IAMStreamConfig *streamConfig = nullptr;
        if (SUCCEEDED(pin->QueryInterface(IID_IAMStreamConfig,
                                          reinterpret_cast<void **>(&streamConfig)))
            && streamConfig) {
            int capabilityCount = 0;
            int capabilitySize = 0;

            if (SUCCEEDED(streamConfig->GetNumberOfCapabilities(&capabilityCount,
                                                                &capabilitySize))) {
                for (int index = 0; index < capabilityCount; ++index) {
                    AM_MEDIA_TYPE *mediaType = nullptr;
                    QByteArray capabilityBuffer(capabilitySize, '\0');

                    const HRESULT result = streamConfig->GetStreamCaps(
                        index, reinterpret_cast<BYTE **>(&mediaType),
                        reinterpret_cast<BYTE *>(capabilityBuffer.data()));

                    if (SUCCEEDED(result) && mediaType) {
                        const QJsonObject format = formatObject(*mediaType);
                        if (!format.isEmpty()) {
                            const QString key = QStringLiteral("%1x%2@%3/%4")
                                .arg(format.value(QStringLiteral("width")).toInt())
                                .arg(format.value(QStringLiteral("height")).toInt())
                                .arg(format.value(QStringLiteral("fps")).toString())
                                .arg(format.value(QStringLiteral("pixelFormat")).toString());

                            if (!seen.contains(key)) {
                                seen.insert(key);
                                formats.append(format);
                            }
                        }

                        if (mediaType->pbFormat)
                            CoTaskMemFree(mediaType->pbFormat);
                        CoTaskMemFree(mediaType);
                    }
                }
            } else {
                errors->append(QStringLiteral("IAMStreamConfig no devolvio capacidades."));
            }

            release(streamConfig);
        }

        release(pin);
    }

    release(pins);
    return formats;
}

QJsonArray videoProcAmpControls(IBaseFilter *filter, QStringList *errors)
{
    struct Entry {
        long property;
        const char *name;
    };

    const Entry entries[] = {
        {VideoProcAmp_Brightness, "Brightness"},
        {VideoProcAmp_Contrast, "Contrast"},
        {VideoProcAmp_Hue, "Hue"},
        {VideoProcAmp_Saturation, "Saturation"},
        {VideoProcAmp_Sharpness, "Sharpness"},
        {VideoProcAmp_Gamma, "Gamma"},
        {VideoProcAmp_ColorEnable, "ColorEnable"},
        {VideoProcAmp_WhiteBalance, "WhiteBalance"},
        {VideoProcAmp_BacklightCompensation, "BacklightCompensation"},
        {VideoProcAmp_Gain, "Gain"}
    };

    QJsonArray controls;

    IAMVideoProcAmp *procAmp = nullptr;
    const HRESULT queryResult = filter->QueryInterface(
        IID_IAMVideoProcAmp, reinterpret_cast<void **>(&procAmp));

    if (FAILED(queryResult) || !procAmp) {
        errors->append(QStringLiteral("IAMVideoProcAmp no disponible (%1).")
                           .arg(hresultText(queryResult)));
    }

    for (const Entry &entry : entries) {
        QJsonObject object;
        object.insert(QStringLiteral("name"), QString::fromLatin1(entry.name));
        object.insert(QStringLiteral("property"), static_cast<int>(entry.property));

        if (!procAmp) {
            object.insert(QStringLiteral("supported"), false);
            object.insert(QStringLiteral("error"), QStringLiteral("IAMVideoProcAmp no disponible"));
            controls.append(object);
            continue;
        }

        long minimum = 0;
        long maximum = 0;
        long step = 0;
        long defaultValue = 0;
        long capabilities = 0;

        const HRESULT rangeResult = procAmp->GetRange(
            entry.property, &minimum, &maximum, &step, &defaultValue, &capabilities);

        if (FAILED(rangeResult)) {
            object.insert(QStringLiteral("supported"), false);
            object.insert(QStringLiteral("error"), hresultText(rangeResult));
            controls.append(object);
            continue;
        }

        object.insert(QStringLiteral("supported"), true);
        object.insert(QStringLiteral("min"), static_cast<int>(minimum));
        object.insert(QStringLiteral("max"), static_cast<int>(maximum));
        object.insert(QStringLiteral("step"), static_cast<int>(step));
        object.insert(QStringLiteral("default"), static_cast<int>(defaultValue));
        object.insert(QStringLiteral("flags"), static_cast<int>(capabilities));
        object.insert(QStringLiteral("auto"),
                      (capabilities & VideoProcAmp_Flags_Auto) != 0);
        object.insert(QStringLiteral("manual"),
                      (capabilities & VideoProcAmp_Flags_Manual) != 0);
        object.insert(QStringLiteral("readOnly"),
                      (capabilities & VideoProcAmp_Flags_Manual) == 0);

        long current = 0;
        long currentFlags = 0;
        const HRESULT getResult = procAmp->Get(entry.property, &current, &currentFlags);
        if (SUCCEEDED(getResult)) {
            object.insert(QStringLiteral("current"), static_cast<int>(current));
            object.insert(QStringLiteral("currentFlags"), static_cast<int>(currentFlags));
        } else {
            object.insert(QStringLiteral("readError"), hresultText(getResult));
        }

        controls.append(object);
    }

    release(procAmp);
    return controls;
}

QJsonArray cameraControls(IBaseFilter *filter, QStringList *errors)
{
    struct Entry {
        long property;
        const char *name;
    };

    const Entry entries[] = {
        {CameraControl_Pan, "Pan"},
        {CameraControl_Tilt, "Tilt"},
        {CameraControl_Roll, "Roll"},
        {CameraControl_Zoom, "Zoom"},
        {CameraControl_Exposure, "Exposure"},
        {CameraControl_Iris, "Iris"},
        {CameraControl_Focus, "Focus"}
    };

    QJsonArray controls;

    IAMCameraControl *cameraControl = nullptr;
    const HRESULT queryResult = filter->QueryInterface(
        IID_IAMCameraControl, reinterpret_cast<void **>(&cameraControl));

    if (FAILED(queryResult) || !cameraControl) {
        errors->append(QStringLiteral("IAMCameraControl no disponible (%1).")
                           .arg(hresultText(queryResult)));
    }

    for (const Entry &entry : entries) {
        QJsonObject object;
        object.insert(QStringLiteral("name"), QString::fromLatin1(entry.name));
        object.insert(QStringLiteral("property"), static_cast<int>(entry.property));

        if (!cameraControl) {
            object.insert(QStringLiteral("supported"), false);
            object.insert(QStringLiteral("error"), QStringLiteral("IAMCameraControl no disponible"));
            controls.append(object);
            continue;
        }

        long minimum = 0;
        long maximum = 0;
        long step = 0;
        long defaultValue = 0;
        long capabilities = 0;

        const HRESULT rangeResult = cameraControl->GetRange(
            entry.property, &minimum, &maximum, &step, &defaultValue, &capabilities);

        if (FAILED(rangeResult)) {
            object.insert(QStringLiteral("supported"), false);
            object.insert(QStringLiteral("error"), hresultText(rangeResult));
            controls.append(object);
            continue;
        }

        object.insert(QStringLiteral("supported"), true);
        object.insert(QStringLiteral("min"), static_cast<int>(minimum));
        object.insert(QStringLiteral("max"), static_cast<int>(maximum));
        object.insert(QStringLiteral("step"), static_cast<int>(step));
        object.insert(QStringLiteral("default"), static_cast<int>(defaultValue));
        object.insert(QStringLiteral("flags"), static_cast<int>(capabilities));
        object.insert(QStringLiteral("auto"),
                      (capabilities & CameraControl_Flags_Auto) != 0);
        object.insert(QStringLiteral("manual"),
                      (capabilities & CameraControl_Flags_Manual) != 0);
        object.insert(QStringLiteral("readOnly"),
                      (capabilities & CameraControl_Flags_Manual) == 0);

        long current = 0;
        long currentFlags = 0;
        const HRESULT getResult = cameraControl->Get(entry.property, &current, &currentFlags);
        if (SUCCEEDED(getResult)) {
            object.insert(QStringLiteral("current"), static_cast<int>(current));
            object.insert(QStringLiteral("currentFlags"), static_cast<int>(currentFlags));
        } else {
            object.insert(QStringLiteral("readError"), hresultText(getResult));
        }

        controls.append(object);
    }

    release(cameraControl);
    return controls;
}

int propertyPageCount(IBaseFilter *filter, QStringList *errors)
{
    ISpecifyPropertyPages *specify = nullptr;
    const HRESULT queryResult = filter->QueryInterface(
        IID_ISpecifyPropertyPages, reinterpret_cast<void **>(&specify));

    if (FAILED(queryResult) || !specify)
        return 0;

    CAUUID pages = {};
    const HRESULT result = specify->GetPages(&pages);
    release(specify);

    if (FAILED(result)) {
        errors->append(QStringLiteral("GetPages fallo (%1).").arg(hresultText(result)));
        return 0;
    }

    const int count = static_cast<int>(pages.cElems);
    if (pages.pElems)
        CoTaskMemFree(pages.pElems);

    return count;
}

QJsonObject deviceObject(IMoniker *moniker)
{
    QJsonObject device;
    QStringList errors;

    IPropertyBag *bag = nullptr;
    if (SUCCEEDED(moniker->BindToStorage(nullptr, nullptr, IID_IPropertyBag,
                                         reinterpret_cast<void **>(&bag)))
        && bag) {
        device.insert(QStringLiteral("name"), readProperty(bag, L"FriendlyName"));
        device.insert(QStringLiteral("description"), readProperty(bag, L"Description"));
        device.insert(QStringLiteral("devicePath"), readProperty(bag, L"DevicePath"));
        release(bag);
    }

    if (device.value(QStringLiteral("name")).toString().isEmpty())
        device.insert(QStringLiteral("name"), QStringLiteral("Dispositivo sin nombre"));

    device.insert(QStringLiteral("backend"), QStringLiteral("DirectShow"));

    IBaseFilter *filter = nullptr;
    const HRESULT bindResult = moniker->BindToObject(
        nullptr, nullptr, IID_IBaseFilter, reinterpret_cast<void **>(&filter));

    if (FAILED(bindResult) || !filter) {
        errors.append(QStringLiteral("No se pudo abrir el filtro: %1")
                          .arg(hresultText(bindResult)));
        device.insert(QStringLiteral("available"), false);
        device.insert(QStringLiteral("formatCount"), 0);
        device.insert(QStringLiteral("formats"), QJsonArray());
        device.insert(QStringLiteral("videoProcAmp"), QJsonArray());
        device.insert(QStringLiteral("cameraControl"), QJsonArray());
        device.insert(QStringLiteral("propertyPages"), 0);
        device.insert(QStringLiteral("errors"), QJsonArray::fromStringList(errors));
        return device;
    }

    FILTER_INFO filterInfo = {};
    if (SUCCEEDED(filter->QueryFilterInfo(&filterInfo))) {
        if (filterInfo.achName[0] != L'\0')
            device.insert(QStringLiteral("filterName"),
                          QString::fromWCharArray(filterInfo.achName));
        if (filterInfo.pGraph)
            filterInfo.pGraph->Release();
    }

    const QJsonArray formats = formatsForFilter(filter, &errors);
    const QJsonArray procAmp = videoProcAmpControls(filter, &errors);
    const QJsonArray camera = cameraControls(filter, &errors);

    device.insert(QStringLiteral("available"), true);
    device.insert(QStringLiteral("formatCount"), formats.size());
    device.insert(QStringLiteral("formats"), formats);
    device.insert(QStringLiteral("videoProcAmp"), procAmp);
    device.insert(QStringLiteral("cameraControl"), camera);
    device.insert(QStringLiteral("propertyPages"), propertyPageCount(filter, &errors));
    device.insert(QStringLiteral("errors"), QJsonArray::fromStringList(errors));

    release(filter);
    return device;
}

QJsonObject enumerateDevices()
{
    QJsonArray devices;
    QStringList errors;

    ICreateDevEnum *deviceEnumerator = nullptr;
    HRESULT result = CoCreateInstance(
        CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
        IID_ICreateDevEnum, reinterpret_cast<void **>(&deviceEnumerator));

    if (FAILED(result) || !deviceEnumerator) {
        errors.append(QStringLiteral("No se pudo crear ICreateDevEnum (%1).")
                          .arg(hresultText(result)));
    } else {
        IEnumMoniker *monikers = nullptr;
        result = deviceEnumerator->CreateClassEnumerator(
            CLSID_VideoInputDeviceCategory, &monikers, 0);

        if (result == S_FALSE) {
            errors.append(QStringLiteral("No hay dispositivos de captura de video."));
        } else if (FAILED(result) || !monikers) {
            errors.append(QStringLiteral("No se pudo enumerar la categoria de video (%1).")
                              .arg(hresultText(result)));
        } else {
            IMoniker *moniker = nullptr;
            while (monikers->Next(1, &moniker, nullptr) == S_OK) {
                devices.append(deviceObject(moniker));
                release(moniker);
            }
            release(monikers);
        }

        release(deviceEnumerator);
    }

    QJsonObject host;
    host.insert(QStringLiteral("os"), QSysInfo::prettyProductName());
    host.insert(QStringLiteral("kernel"), QSysInfo::kernelVersion());
    host.insert(QStringLiteral("architecture"), QSysInfo::currentCpuArchitecture());

    QJsonObject root;
    root.insert(QStringLiteral("generatedAt"),
                QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    root.insert(QStringLiteral("host"), host);
    root.insert(QStringLiteral("deviceCount"), devices.size());
    root.insert(QStringLiteral("devices"), devices);
    root.insert(QStringLiteral("errors"), QJsonArray::fromStringList(errors));
    return root;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);
    application.setApplicationName(QStringLiteral("video-probe"));

    QString output = QDir::current().filePath(QStringLiteral("video-probe.json"));
    const QStringList arguments = application.arguments();
    const int outputIndex = arguments.indexOf(QStringLiteral("--output"));
    if (outputIndex >= 0 && outputIndex + 1 < arguments.size())
        output = arguments.at(outputIndex + 1);

    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool mustUninitialize = SUCCEEDED(comResult);
    if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE) {
        QTextStream errorStream(stderr);
        errorStream << "No se pudo inicializar COM: "
                    << hresultText(comResult) << "\n";
        return 1;
    }

    const QJsonObject root = enumerateDevices();

    QSaveFile file(output);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream errorStream(stderr);
        errorStream << "No se pudo escribir " << output << ": "
                    << file.errorString() << "\n";
        if (mustUninitialize)
            CoUninitialize();
        return 1;
    }

    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        QTextStream errorStream(stderr);
        errorStream << "No se pudo cerrar " << output << ": "
                    << file.errorString() << "\n";
        if (mustUninitialize)
            CoUninitialize();
        return 1;
    }

    QTextStream outputStream(stdout);
    outputStream << "V-ACTA video-probe\n"
                 << "Dispositivos: " << root.value(QStringLiteral("deviceCount")).toInt()
                 << "\nJSON: " << QDir::toNativeSeparators(output) << "\n";

    if (mustUninitialize)
        CoUninitialize();

    return 0;
}
