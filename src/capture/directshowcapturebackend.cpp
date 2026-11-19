#include "capture/directshowcapturebackend.h"

#include "capture/videodevicepropertiesservice.h"

#include <QByteArray>
#include <QDebug>
#include <QImage>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <dshow.h>
#include <dvdmedia.h>
#include <ocidl.h>
#include <olectl.h>
#include <qedit.h>
#include <strmif.h>
#include <uuids.h>

namespace {

const CLSID kClsidSampleGrabber = {
    0xC1F400A0, 0x3F08, 0x11D3,
    {0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37}
};

const CLSID kClsidNullRenderer = {
    0xC1F400A4, 0x3F08, 0x11D3,
    {0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37}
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

void freeMediaTypeContents(AM_MEDIA_TYPE *type)
{
    if (!type)
        return;

    if (type->cbFormat && type->pbFormat)
        CoTaskMemFree(type->pbFormat);

    type->cbFormat = 0;
    type->pbFormat = nullptr;
}

void freeMediaType(AM_MEDIA_TYPE *type)
{
    if (!type)
        return;

    freeMediaTypeContents(type);
    CoTaskMemFree(type);
}

bool copyMediaType(const AM_MEDIA_TYPE &source, AM_MEDIA_TYPE *destination)
{
    if (!destination)
        return false;

    *destination = source;
    destination->pUnk = nullptr;
    destination->pbFormat = nullptr;

    if (source.cbFormat && source.pbFormat) {
        destination->pbFormat =
            reinterpret_cast<BYTE *>(CoTaskMemAlloc(source.cbFormat));
        if (!destination->pbFormat) {
            destination->cbFormat = 0;
            return false;
        }
        memcpy(destination->pbFormat, source.pbFormat, source.cbFormat);
    }

    return true;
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
    return QStringLiteral("Desconocido");
}

bool isSupportedNativePixel(const QString &pixel)
{
    return pixel == QStringLiteral("MJPEG")
        || pixel == QStringLiteral("YUY2")
        || pixel == QStringLiteral("UYVY")
        || pixel == QStringLiteral("NV12")
        || pixel == QStringLiteral("RGB24")
        || pixel == QStringLiteral("RGB32");
}

struct ProcAmpEntry
{
    long property;
    const char *name;
};

struct CameraEntry
{
    long property;
    const char *name;
};

void appendProcAmp(IAMVideoProcAmp *procAmp, long property, const char *name,
                   QList<VideoControlInfo> *controls)
{
    if (!procAmp || !controls)
        return;

    long minimum = 0;
    long maximum = 0;
    long step = 0;
    long defaultValue = 0;
    long capabilities = 0;

    if (FAILED(procAmp->GetRange(property, &minimum, &maximum, &step,
                                 &defaultValue, &capabilities))) {
        return;
    }

    long current = defaultValue;
    long currentFlags = 0;
    const HRESULT getResult =
        procAmp->Get(property, &current, &currentFlags);
    if (FAILED(getResult))
        current = defaultValue;

    VideoControlInfo control;
    control.id = QStringLiteral("procamp:%1").arg(property);
    control.name = QString::fromUtf8(name);
    control.kind = VideoControlInfo::VideoProcAmp;
    control.property = static_cast<int>(property);
    control.minimum = static_cast<int>(minimum);
    control.maximum = static_cast<int>(maximum);
    control.step = qMax(1, static_cast<int>(step));
    control.defaultValue = static_cast<int>(defaultValue);
    control.currentValue = static_cast<int>(current);
    control.capabilities = static_cast<int>(capabilities);
    control.autoSupported =
        (capabilities & VideoProcAmp_Flags_Auto) != 0;
    control.manualSupported =
        (capabilities & VideoProcAmp_Flags_Manual) != 0;
    control.readOnly = !control.manualSupported;
    control.automatic =
        (currentFlags & VideoProcAmp_Flags_Auto) != 0;

    controls->append(control);
}

void appendCameraControl(IAMCameraControl *camera, long property,
                         const char *name,
                         QList<VideoControlInfo> *controls)
{
    if (!camera || !controls)
        return;

    long minimum = 0;
    long maximum = 0;
    long step = 0;
    long defaultValue = 0;
    long capabilities = 0;

    if (FAILED(camera->GetRange(property, &minimum, &maximum, &step,
                                &defaultValue, &capabilities))) {
        return;
    }

    long current = defaultValue;
    long currentFlags = 0;
    if (FAILED(camera->Get(property, &current, &currentFlags)))
        current = defaultValue;

    VideoControlInfo control;
    control.id = QStringLiteral("camera:%1").arg(property);
    control.name = QString::fromUtf8(name);
    control.kind = VideoControlInfo::CameraControl;
    control.property = static_cast<int>(property);
    control.minimum = static_cast<int>(minimum);
    control.maximum = static_cast<int>(maximum);
    control.step = qMax(1, static_cast<int>(step));
    control.defaultValue = static_cast<int>(defaultValue);
    control.currentValue = static_cast<int>(current);
    control.capabilities = static_cast<int>(capabilities);
    control.autoSupported =
        (capabilities & CameraControl_Flags_Auto) != 0;
    control.manualSupported =
        (capabilities & CameraControl_Flags_Manual) != 0;
    control.readOnly = !control.manualSupported;
    control.automatic =
        (currentFlags & CameraControl_Flags_Auto) != 0;

    controls->append(control);
}

void enumerateControls(IBaseFilter *source,
                       QList<VideoControlInfo> *controls)
{
    if (!source || !controls)
        return;

    controls->clear();

    IAMVideoProcAmp *procAmp = nullptr;
    if (SUCCEEDED(source->QueryInterface(
            IID_IAMVideoProcAmp,
            reinterpret_cast<void **>(&procAmp)))
        && procAmp) {
        const ProcAmpEntry entries[] = {
            {VideoProcAmp_Brightness, "Brillo"},
            {VideoProcAmp_Contrast, "Contraste"},
            {VideoProcAmp_Hue, "Matiz"},
            {VideoProcAmp_Saturation, "Saturación"},
            {VideoProcAmp_Sharpness, "Nitidez"},
            {VideoProcAmp_Gamma, "Gamma"},
            {VideoProcAmp_ColorEnable, "Color"},
            {VideoProcAmp_WhiteBalance, "Balance de blancos"},
            {VideoProcAmp_BacklightCompensation, "Compensación de contraluz"},
            {VideoProcAmp_Gain, "Ganancia"}
        };

        for (const ProcAmpEntry &entry : entries)
            appendProcAmp(procAmp, entry.property, entry.name, controls);

        procAmp->Release();
    }

    IAMCameraControl *camera = nullptr;
    if (SUCCEEDED(source->QueryInterface(
            IID_IAMCameraControl,
            reinterpret_cast<void **>(&camera)))
        && camera) {
        const CameraEntry entries[] = {
            {CameraControl_Pan, "Panorámica"},
            {CameraControl_Tilt, "Inclinación"},
            {CameraControl_Roll, "Rotación"},
            {CameraControl_Zoom, "Zoom"},
            {CameraControl_Exposure, "Exposición"},
            {CameraControl_Iris, "Iris"},
            {CameraControl_Focus, "Enfoque"}
        };

        for (const CameraEntry &entry : entries)
            appendCameraControl(camera, entry.property, entry.name, controls);

        camera->Release();
    }
}

struct VideoTypeInfo
{
    int width = 0;
    int height = 0;
    double fps = 0.0;
    QString pixelFormat;
    bool bottomUp = false;
};

VideoTypeInfo videoTypeInfo(const AM_MEDIA_TYPE &type)
{
    VideoTypeInfo info;

    if (type.formattype == FORMAT_VideoInfo && type.pbFormat) {
        const auto *videoInfo =
            reinterpret_cast<const VIDEOINFOHEADER *>(type.pbFormat);
        info.width = qAbs(static_cast<int>(videoInfo->bmiHeader.biWidth));
        info.height = qAbs(static_cast<int>(videoInfo->bmiHeader.biHeight));
        info.bottomUp = videoInfo->bmiHeader.biHeight > 0;
        info.fps = videoInfo->AvgTimePerFrame > 0
            ? 10000000.0 / static_cast<double>(videoInfo->AvgTimePerFrame)
            : 0.0;
    } else if (type.formattype == FORMAT_VideoInfo2 && type.pbFormat) {
        const auto *videoInfo =
            reinterpret_cast<const VIDEOINFOHEADER2 *>(type.pbFormat);
        info.width = qAbs(static_cast<int>(videoInfo->bmiHeader.biWidth));
        info.height = qAbs(static_cast<int>(videoInfo->bmiHeader.biHeight));
        info.bottomUp = videoInfo->bmiHeader.biHeight > 0;
        info.fps = videoInfo->AvgTimePerFrame > 0
            ? 10000000.0 / static_cast<double>(videoInfo->AvgTimePerFrame)
            : 0.0;
    }

    info.pixelFormat = subtypeName(type.subtype);
    return info;
}

void enumerateFormats(IAMStreamConfig *config, QList<VideoFormatInfo> *formats)
{
    if (!config || !formats)
        return;

    int count = 0;
    int capabilitySize = 0;
    if (FAILED(config->GetNumberOfCapabilities(&count, &capabilitySize))
        || count <= 0) {
        return;
    }

    QSet<QString> seen;
    QList<VideoFormatInfo> result;

    for (int index = 0; index < count; ++index) {
        AM_MEDIA_TYPE *candidate = nullptr;
        QByteArray buffer(capabilitySize, '\0');

        if (FAILED(config->GetStreamCaps(
                index, &candidate, reinterpret_cast<BYTE *>(buffer.data())))
            || !candidate) {
            freeMediaType(candidate);
            continue;
        }

        const VideoTypeInfo info = videoTypeInfo(*candidate);
        freeMediaType(candidate);

        if (info.width <= 0 || info.height <= 0 || info.fps <= 0.0)
            continue;
        if (!isSupportedNativePixel(info.pixelFormat))
            continue;

        VideoFormatInfo format;
        format.resolution = QSize(info.width, info.height);
        format.minFrameRate = static_cast<float>(info.fps);
        format.maxFrameRate = static_cast<float>(info.fps);
        format.pixelFormatName = info.pixelFormat;
        format.cameraFormat = QCameraFormat();

        if (!seen.contains(format.key())) {
            seen.insert(format.key());
            result.append(format);
        }
    }

    std::sort(result.begin(), result.end(),
              [](const VideoFormatInfo &left, const VideoFormatInfo &right) {
                  const qint64 leftArea = static_cast<qint64>(left.resolution.width())
                      * left.resolution.height();
                  const qint64 rightArea = static_cast<qint64>(right.resolution.width())
                      * right.resolution.height();
                  if (leftArea != rightArea)
                      return leftArea > rightArea;
                  if (left.pixelFormatName != right.pixelFormatName)
                      return left.pixelFormatName < right.pixelFormatName;
                  return left.maxFrameRate > right.maxFrameRate;
              });

    *formats = result;
}

IPin *findOutputPin(IBaseFilter *filter)
{
    IEnumPins *pins = nullptr;
    if (!filter || FAILED(filter->EnumPins(&pins)) || !pins)
        return nullptr;

    IPin *firstOutput = nullptr;
    IPin *pin = nullptr;
    while (pins->Next(1, &pin, nullptr) == S_OK) {
        PIN_DIRECTION direction = PINDIR_INPUT;
        if (SUCCEEDED(pin->QueryDirection(&direction))
            && direction == PINDIR_OUTPUT) {
            IAMStreamConfig *config = nullptr;
            if (SUCCEEDED(pin->QueryInterface(
                    IID_IAMStreamConfig,
                    reinterpret_cast<void **>(&config)))
                && config) {
                config->Release();
                release(firstOutput);
                pins->Release();
                return pin;
            }
            if (!firstOutput)
                firstOutput = pin;
            else
                release(pin);
            continue;
        }
        release(pin);
    }

    pins->Release();
    return firstOutput;
}

IPin *findInputPin(IBaseFilter *filter)
{
    IEnumPins *pins = nullptr;
    if (!filter || FAILED(filter->EnumPins(&pins)) || !pins)
        return nullptr;

    IPin *pin = nullptr;
    while (pins->Next(1, &pin, nullptr) == S_OK) {
        PIN_DIRECTION direction = PINDIR_OUTPUT;
        if (SUCCEEDED(pin->QueryDirection(&direction))
            && direction == PINDIR_INPUT) {
            pins->Release();
            return pin;
        }
        release(pin);
    }

    pins->Release();
    return nullptr;
}

bool chooseMediaType(IAMStreamConfig *config, const VideoFormatInfo &requested,
                     VideoFormatInfo *selected, AM_MEDIA_TYPE *selectedType,
                     QString *error)
{    if (!config)
        return false;

    int count = 0;
    int capabilitySize = 0;
    const HRESULT countResult =
        config->GetNumberOfCapabilities(&count, &capabilitySize);

    if (FAILED(countResult) || count <= 0) {
        if (error) {
            *error = QStringLiteral("IAMStreamConfig no devolvió formatos (%1).")
                         .arg(hresultText(countResult));
        }
        return false;
    }

    AM_MEDIA_TYPE *best = nullptr;
    double bestScore = 1.0e30;
    VideoTypeInfo bestInfo;

    for (int index = 0; index < count; ++index) {
        AM_MEDIA_TYPE *candidate = nullptr;
        QByteArray buffer(capabilitySize, '\0');

        const HRESULT result = config->GetStreamCaps(
            index, &candidate, reinterpret_cast<BYTE *>(buffer.data()));
        if (FAILED(result) || !candidate) {
            freeMediaType(candidate);
            continue;
        }

        const VideoTypeInfo info = videoTypeInfo(*candidate);
        if (info.width <= 0 || info.height <= 0 || info.fps <= 0.0) {
            freeMediaType(candidate);
            continue;
        }

        double score = 0.0;
        const int targetWidth = requested.resolution.isValid()
            ? requested.resolution.width() : 1920;
        const int targetHeight = requested.resolution.isValid()
            ? requested.resolution.height() : 1080;

        score += qAbs(info.width - targetWidth) * 100.0;
        score += qAbs(info.height - targetHeight) * 100.0;

        if (!requested.pixelFormatName.isEmpty()) {
            if (info.pixelFormat.compare(requested.pixelFormatName,
                                         Qt::CaseInsensitive) == 0) {
                score -= 10000.0;
            } else {
                score += 10000.0;
            }
        }

        if (requested.maxFrameRate > 0.0f)
            score += qAbs(info.fps - requested.maxFrameRate) * 10.0;

        if (score < bestScore) {
            freeMediaType(best);
            best = candidate;
            bestScore = score;
            bestInfo = info;
        } else {
            freeMediaType(candidate);
        }
    }

    if (!best) {
        if (error)
            *error = QStringLiteral("No hay un formato de vídeo utilizable.");
        return false;
    }

    const HRESULT setResult = config->SetFormat(best);
    if (FAILED(setResult)) {
        if (error) {
            *error = QStringLiteral("No se pudo fijar el formato de captura (%1).")
                         .arg(hresultText(setResult));
        }
        freeMediaType(best);
        return false;
    }

    if (selected) {
        selected->resolution = QSize(bestInfo.width, bestInfo.height);
        selected->minFrameRate = static_cast<float>(bestInfo.fps);
        selected->maxFrameRate = static_cast<float>(bestInfo.fps);
        selected->pixelFormatName = bestInfo.pixelFormat;
        selected->cameraFormat = QCameraFormat();
    }

    if (selectedType) {
        freeMediaTypeContents(selectedType);
        if (!copyMediaType(*best, selectedType)) {
            if (error) {
                *error = QStringLiteral(
                    "No se pudo copiar el formato nativo de la cámara.");
            }
            freeMediaType(best);
            return false;
        }
    }

    freeMediaType(best);
    return true;
}

IBaseFilter *createSourceFilter(const QString &devicePath, QString *error)
{
    const VideoDeviceInfo device =
        VideoDevicePropertiesService::device(devicePath);
    const QString targetName = device.name;

    ICreateDevEnum *deviceEnum = nullptr;
    HRESULT result = CoCreateInstance(CLSID_SystemDeviceEnum, nullptr,
                                      CLSCTX_INPROC_SERVER, IID_ICreateDevEnum,
                                      reinterpret_cast<void **>(&deviceEnum));
    if (FAILED(result) || !deviceEnum) {
        if (error) {
            *error = QStringLiteral("No se pudo enumerar DirectShow (%1).")
                         .arg(hresultText(result));
        }
        return nullptr;
    }

    IEnumMoniker *monikers = nullptr;
    result = deviceEnum->CreateClassEnumerator(CLSID_VideoInputDeviceCategory,
                                               &monikers, 0);
    deviceEnum->Release();

    if (result != S_OK || !monikers) {
        if (error)
            *error = QStringLiteral("No hay cámaras DirectShow disponibles.");
        release(monikers);
        return nullptr;
    }

    IBaseFilter *found = nullptr;
    IBaseFilter *single = nullptr;
    int deviceCount = 0;

    IMoniker *moniker = nullptr;
    while (monikers->Next(1, &moniker, nullptr) == S_OK) {
        ++deviceCount;

        IPropertyBag *bag = nullptr;
        QString friendlyName;
        QString dshowPath;
        if (SUCCEEDED(moniker->BindToStorage(nullptr, nullptr, IID_IPropertyBag,
                                             reinterpret_cast<void **>(&bag)))
            && bag) {
            friendlyName = readProperty(bag, L"FriendlyName");
            dshowPath = readProperty(bag, L"DevicePath");
            bag->Release();
        }

        const bool matchesPath = !devicePath.isEmpty() && dshowPath == devicePath;
        const bool matchesName = !targetName.isEmpty()
            && friendlyName.compare(targetName, Qt::CaseInsensitive) == 0;

        if (matchesPath || matchesName) {
            IBaseFilter *source = nullptr;
            if (SUCCEEDED(moniker->BindToObject(nullptr, nullptr, IID_IBaseFilter,
                                                reinterpret_cast<void **>(&source)))
                && source) {
                found = source;
                moniker->Release();
                break;
            }
        }

        if (!single && deviceCount == 1) {
            IBaseFilter *source = nullptr;
            if (SUCCEEDED(moniker->BindToObject(nullptr, nullptr, IID_IBaseFilter,
                                                reinterpret_cast<void **>(&source)))
                && source) {
                single = source;
            }
        }

        moniker->Release();
    }

    monikers->Release();

    if (found)
        return found;

    if (single && deviceCount == 1)
        return single;

    release(single);

    if (error) {
        *error = QStringLiteral("No se encontró la cámara en DirectShow: %1")
                     .arg(targetName.isEmpty() ? devicePath : targetName);
    }
    return nullptr;
}

bool copyConnectedType(ISampleGrabber *grabber, AM_MEDIA_TYPE *destination)
{
    AM_MEDIA_TYPE type = {};
    if (!grabber || FAILED(grabber->GetConnectedMediaType(&type)))
        return false;

    *destination = type;
    destination->pUnk = nullptr;
    destination->pbFormat = nullptr;

    if (type.cbFormat && type.pbFormat) {
        destination->pbFormat =
            reinterpret_cast<BYTE *>(CoTaskMemAlloc(type.cbFormat));
        if (!destination->pbFormat) {
            destination->cbFormat = 0;
            CoTaskMemFree(type.pbFormat);
            return false;
        }
        memcpy(destination->pbFormat, type.pbFormat, type.cbFormat);
    }

    freeMediaTypeContents(&type);
    return true;
}

inline void yuvToRgb(int y, int u, int v, int *red, int *green, int *blue)
{
    const int c = qMax(0, y - 16);
    const int d = u - 128;
    const int e = v - 128;

    *red = qBound(0, (298 * c + 409 * e + 128) >> 8, 255);
    *green = qBound(0, (298 * c - 100 * d - 208 * e + 128) >> 8, 255);
    *blue = qBound(0, (298 * c + 516 * d + 128) >> 8, 255);
}

QImage imageFromYuy2(const BYTE *buffer, int width, int height, int length)
{
    if (!buffer || width < 2 || height <= 0 || length < width * height * 2)
        return QImage();

    QImage image(width, height, QImage::Format_RGB888);
    if (image.isNull())
        return image;

    for (int y = 0; y < height; ++y) {
        const BYTE *source = buffer + y * width * 2;
        uchar *destination = image.scanLine(y);

        for (int x = 0; x < width; x += 2) {
            const int y0 = source[0];
            const int u = source[1];
            const int y1 = source[2];
            const int v = source[3];

            int r = 0;
            int g = 0;
            int b = 0;

            yuvToRgb(y0, u, v, &r, &g, &b);
            destination[0] = static_cast<uchar>(r);
            destination[1] = static_cast<uchar>(g);
            destination[2] = static_cast<uchar>(b);

            yuvToRgb(y1, u, v, &r, &g, &b);
            destination[3] = static_cast<uchar>(r);
            destination[4] = static_cast<uchar>(g);
            destination[5] = static_cast<uchar>(b);

            source += 4;
            destination += 6;
        }
    }

    return image;
}

QImage imageFromUyvy(const BYTE *buffer, int width, int height, int length)
{
    if (!buffer || width < 2 || height <= 0 || length < width * height * 2)
        return QImage();

    QImage image(width, height, QImage::Format_RGB888);
    if (image.isNull())
        return image;

    for (int y = 0; y < height; ++y) {
        const BYTE *source = buffer + y * width * 2;
        uchar *destination = image.scanLine(y);

        for (int x = 0; x < width; x += 2) {
            const int u = source[0];
            const int y0 = source[1];
            const int v = source[2];
            const int y1 = source[3];

            int r = 0;
            int g = 0;
            int b = 0;

            yuvToRgb(y0, u, v, &r, &g, &b);
            destination[0] = static_cast<uchar>(r);
            destination[1] = static_cast<uchar>(g);
            destination[2] = static_cast<uchar>(b);

            yuvToRgb(y1, u, v, &r, &g, &b);
            destination[3] = static_cast<uchar>(r);
            destination[4] = static_cast<uchar>(g);
            destination[5] = static_cast<uchar>(b);

            source += 4;
            destination += 6;
        }
    }

    return image;
}

QImage imageFromNv12(const BYTE *buffer, int width, int height, int length)
{
    if (!buffer || width < 2 || height < 2
        || length < width * height + width * (height / 2)) {
        return QImage();
    }

    QImage image(width, height, QImage::Format_RGB888);
    if (image.isNull())
        return image;

    const BYTE *yPlane = buffer;
    const BYTE *uvPlane = buffer + width * height;

    for (int y = 0; y < height; y += 2) {
        const BYTE *y0Row = yPlane + y * width;
        const BYTE *y1Row = yPlane + qMin(y + 1, height - 1) * width;
        const BYTE *uvRow = uvPlane + (y / 2) * width;
        uchar *destination0 = image.scanLine(y);
        uchar *destination1 = image.scanLine(qMin(y + 1, height - 1));

        for (int x = 0; x < width; x += 2) {
            const int u = uvRow[x];
            const int v = uvRow[x + 1];

            int r = 0;
            int g = 0;
            int b = 0;

            yuvToRgb(y0Row[x], u, v, &r, &g, &b);
            destination0[x * 3] = static_cast<uchar>(r);
            destination0[x * 3 + 1] = static_cast<uchar>(g);
            destination0[x * 3 + 2] = static_cast<uchar>(b);

            yuvToRgb(y0Row[x + 1], u, v, &r, &g, &b);
            destination0[(x + 1) * 3] = static_cast<uchar>(r);
            destination0[(x + 1) * 3 + 1] = static_cast<uchar>(g);
            destination0[(x + 1) * 3 + 2] = static_cast<uchar>(b);

            yuvToRgb(y1Row[x], u, v, &r, &g, &b);
            destination1[x * 3] = static_cast<uchar>(r);
            destination1[x * 3 + 1] = static_cast<uchar>(g);
            destination1[x * 3 + 2] = static_cast<uchar>(b);

            yuvToRgb(y1Row[x + 1], u, v, &r, &g, &b);
            destination1[(x + 1) * 3] = static_cast<uchar>(r);
            destination1[(x + 1) * 3 + 1] = static_cast<uchar>(g);
            destination1[(x + 1) * 3 + 2] = static_cast<uchar>(b);
        }
    }

    return image;
}

} // namespace

class SampleGrabberCallback;

class DirectShowCaptureBackendPrivate
{
public:
    explicit DirectShowCaptureBackendPrivate(DirectShowCaptureBackend *owner)
        : q(owner) {}

    bool start(const QString &devicePath, const VideoFormatInfo &format,
               QString *error);
    void stop();
    bool isActive() const { return active.load(); }
    QString activeDevicePath() const;
    VideoFormatInfo activeFormat() const;
    QList<VideoFormatInfo> formats() const;
    QList<VideoControlInfo> controls() const;
    bool setControl(const QString &id, int value, bool automatic, QString *error);
    void onSample(IMediaSample *sample);
    void cleanup();

    DirectShowCaptureBackend *q = nullptr;
    std::atomic<bool> active{false};

    IGraphBuilder *graph = nullptr;
    IBaseFilter *source = nullptr;
    IBaseFilter *grabberFilter = nullptr;
    IBaseFilter *nullRenderer = nullptr;
    ISampleGrabber *grabber = nullptr;
    IMediaControl *control = nullptr;
    SampleGrabberCallback *callback = nullptr;

    AM_MEDIA_TYPE connectedType = {};
    bool hasConnectedType = false;
    AM_MEDIA_TYPE sourceType = {};
    bool hasSourceType = false;
    VideoFormatInfo formatInfo;
    QList<VideoFormatInfo> nativeFormats;
    QList<VideoControlInfo> nativeControls;
    QString devicePath;
    bool comInitialized = false;
    mutable QMutex mutex;
};

class SampleGrabberCallback : public ISampleGrabberCB
{
public:
    explicit SampleGrabberCallback(DirectShowCaptureBackendPrivate *owner)
        : m_owner(owner) {}

    virtual ~SampleGrabberCallback() = default;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,
                                             void **object) override
    {
        if (!object)
            return E_POINTER;

        if (IsEqualIID(riid, IID_IUnknown)
            || IsEqualIID(riid, IID_ISampleGrabberCB)) {
            *object = static_cast<ISampleGrabberCB *>(this);
            AddRef();
            return S_OK;
        }

        *object = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override
    {
        return ++m_referenceCount;
    }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --m_referenceCount;
        if (count == 0)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE SampleCB(double, IMediaSample *sample) override
    {
        if (m_owner && sample)
            m_owner->onSample(sample);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE BufferCB(double, BYTE *, LONG) override
    {
        return S_OK;
    }

private:
    std::atomic<ULONG> m_referenceCount{1};
    DirectShowCaptureBackendPrivate *m_owner = nullptr;
};

bool DirectShowCaptureBackendPrivate::start(const QString &path,
                                            const VideoFormatInfo &requested,
                                            QString *error)
{
    stop();

    const HRESULT comResult =
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(comResult)) {
        comInitialized = true;
    } else if (comResult != RPC_E_CHANGED_MODE) {
        if (error) {
            *error = QStringLiteral("No se pudo inicializar COM (%1).")
                         .arg(hresultText(comResult));
        }
        return false;
    }

    devicePath = path;

    HRESULT result = CoCreateInstance(CLSID_FilterGraph, nullptr,
                                      CLSCTX_INPROC_SERVER, IID_IGraphBuilder,
                                      reinterpret_cast<void **>(&graph));
    if (FAILED(result) || !graph) {
        if (error)
            *error = QStringLiteral("No se pudo crear el grafo DirectShow (%1).")
                         .arg(hresultText(result));
        cleanup();
        return false;
    }

    source = createSourceFilter(path, error);
    if (!source) {
        cleanup();
        return false;
    }

    result = graph->AddFilter(source, L"V-ACTA Video Capture");
    if (FAILED(result)) {
        if (error) {
            *error = QStringLiteral("No se pudo añadir la cámara al grafo (%1).")
                         .arg(hresultText(result));
        }
        cleanup();
        return false;
    }

    {
        QList<VideoControlInfo> discovered;
        enumerateControls(source, &discovered);
        QMutexLocker locker(&mutex);
        nativeControls = discovered;
    }

    result = CoCreateInstance(kClsidSampleGrabber, nullptr,
                              CLSCTX_INPROC_SERVER, IID_IBaseFilter,
                              reinterpret_cast<void **>(&grabberFilter));
    if (FAILED(result) || !grabberFilter) {
        if (error) {
            *error = QStringLiteral("No se pudo crear SampleGrabber (%1).")
                         .arg(hresultText(result));
        }
        cleanup();
        return false;
    }

    result = grabberFilter->QueryInterface(
        IID_ISampleGrabber, reinterpret_cast<void **>(&grabber));
    if (FAILED(result) || !grabber) {
        if (error) {
            *error = QStringLiteral("SampleGrabber no disponible (%1).")
                         .arg(hresultText(result));
        }
        cleanup();
        return false;
    }

    result = CoCreateInstance(kClsidNullRenderer, nullptr,
                              CLSCTX_INPROC_SERVER, IID_IBaseFilter,
                              reinterpret_cast<void **>(&nullRenderer));
    if (FAILED(result) || !nullRenderer) {
        if (error) {
            *error = QStringLiteral("No se pudo crear NullRenderer (%1).")
                         .arg(hresultText(result));
        }
        cleanup();
        return false;
    }

    graph->AddFilter(grabberFilter, L"V-ACTA Sample Grabber");
    graph->AddFilter(nullRenderer, L"V-ACTA Null Renderer");

    IPin *outputPin = findOutputPin(source);
    bool formatSelected = false;
    if (outputPin) {
        IAMStreamConfig *streamConfig = nullptr;
        if (SUCCEEDED(outputPin->QueryInterface(
                IID_IAMStreamConfig,
                reinterpret_cast<void **>(&streamConfig)))
            && streamConfig) {
            formatSelected =
                chooseMediaType(streamConfig, requested, &formatInfo,
                                &sourceType, nullptr);
            hasSourceType = formatSelected;

            QList<VideoFormatInfo> discovered;
            enumerateFormats(streamConfig, &discovered);
            {
                QMutexLocker locker(&mutex);
                nativeFormats = discovered;
            }

            streamConfig->Release();
        }
        outputPin->Release();
    }

    if (requested.isValid() && !formatSelected) {
        if (error) {
            *error = QStringLiteral(
                "La cámara no ofreció un formato DirectShow compatible.");
        }
        cleanup();
        return false;
    }

    if (formatSelected) {
        const QString pixel = formatInfo.pixelFormatName;
        if (!isSupportedNativePixel(pixel)) {
            if (error) {
                *error = QStringLiteral(
                    "El formato nativo %1 no tiene conversión a RGB.")
                             .arg(pixel);
            }
            cleanup();
            return false;
        }
    }

    // El SampleGrabber recibe el formato nativo; la conversión a RGB se hace
    // en onSample() para no depender de un conversor de color externo.
    result = grabber->SetMediaType(hasSourceType ? &sourceType : nullptr);
    if (FAILED(result)) {
        if (error) {
            *error = QStringLiteral("La cámara no aceptó su formato nativo (%1).")
                         .arg(hresultText(result));
        }
        cleanup();
        return false;
    }

    grabber->SetBufferSamples(FALSE);
    callback = new SampleGrabberCallback(this);
    result = grabber->SetCallback(callback, 0);
    if (FAILED(result)) {
        if (error) {
            *error = QStringLiteral("No se pudo registrar el callback (%1).")
                         .arg(hresultText(result));
        }
        cleanup();
        return false;
    }

    // La referencia propia se libera en cleanup(), después del SampleGrabber.

    // Conexión directa de pines. RenderStream devolvía E_INVALIDARG con esta
    // cámara; Connect permite además que el grafo inserte el conversor de
    // color necesario para llegar a RGB24.
    IPin *sourcePin = findOutputPin(source);
    IPin *grabberInput = findInputPin(grabberFilter);
    IPin *grabberOutput = findOutputPin(grabberFilter);
    IPin *nullInput = findInputPin(nullRenderer);

    if (!sourcePin || !grabberInput || !grabberOutput || !nullInput) {
        if (error) {
            *error = QStringLiteral(
                "El grafo DirectShow no tiene todos los pines necesarios.");
        }
        release(sourcePin);
        release(grabberInput);
        release(grabberOutput);
        release(nullInput);
        cleanup();
        return false;
    }

    result = graph->Connect(sourcePin, grabberInput);
    if (FAILED(result)) {
        if (error) {
            *error = QStringLiteral(
                "No se pudo conectar la cámara con SampleGrabber (%1).")
                         .arg(hresultText(result));
        }
        release(sourcePin);
        release(grabberInput);
        release(grabberOutput);
        release(nullInput);
        cleanup();
        return false;
    }

    result = graph->Connect(grabberOutput, nullInput);
    release(sourcePin);
    release(grabberInput);
    release(grabberOutput);
    release(nullInput);

    if (FAILED(result)) {
        if (error) {
            *error = QStringLiteral(
                "No se pudo conectar SampleGrabber con NullRenderer (%1).")
                         .arg(hresultText(result));
        }
        cleanup();
        return false;
    }

    if (copyConnectedType(grabber, &connectedType)) {
        hasConnectedType = true;

        const VideoTypeInfo info = videoTypeInfo(connectedType);
        if (info.width > 0 && info.height > 0) {
            if (!formatInfo.isValid() || formatInfo.resolution.isEmpty())
                formatInfo.resolution = QSize(info.width, info.height);
        }
        if (info.fps > 0.0 && formatInfo.maxFrameRate <= 0.0f) {
            formatInfo.minFrameRate = static_cast<float>(info.fps);
            formatInfo.maxFrameRate = static_cast<float>(info.fps);
        }
        if (formatInfo.pixelFormatName.isEmpty())
            formatInfo.pixelFormatName = info.pixelFormat;
    }

    result = graph->QueryInterface(IID_IMediaControl,
                                   reinterpret_cast<void **>(&control));
    if (FAILED(result) || !control) {
        if (error) {
            *error = QStringLiteral("No se pudo controlar el grafo (%1).")
                         .arg(hresultText(result));
        }
        cleanup();
        return false;
    }

    result = control->Run();
    if (FAILED(result)) {
        if (error) {
            *error = QStringLiteral("No se pudo iniciar DirectShow (%1).")
                         .arg(hresultText(result));
        }
        cleanup();
        return false;
    }

    if (!formatInfo.isValid()) {
        formatInfo.resolution = QSize(1920, 1080);
        formatInfo.minFrameRate = 30.0f;
        formatInfo.maxFrameRate = 30.0f;
        formatInfo.pixelFormatName = QStringLiteral("RGB24");
    }

    active.store(true);
    q->m_generation.fetch_add(1);
    emit q->captureStarted();
    emit q->formatChanged(formatInfo.resolution, formatInfo.maxFrameRate);
    return true;
}

void DirectShowCaptureBackendPrivate::stop()
{
    const bool wasActive = active.exchange(false);
    q->m_generation.fetch_add(1);

    if (control)
        control->Stop();

    release(control);
    release(grabber);
    release(nullRenderer);
    release(grabberFilter);
    release(source);
    release(graph);

    if (callback) {
        callback->Release();
        callback = nullptr;
    }

    if (hasConnectedType) {
        freeMediaTypeContents(&connectedType);
        connectedType = {};
        hasConnectedType = false;
    }

    if (hasSourceType) {
        freeMediaTypeContents(&sourceType);
        sourceType = {};
        hasSourceType = false;
    }

    if (comInitialized) {
        CoUninitialize();
        comInitialized = false;
    }

    {
        QMutexLocker locker(&mutex);
        devicePath.clear();
        formatInfo = VideoFormatInfo();
        nativeFormats.clear();
        nativeControls.clear();
    }

    if (wasActive)
        emit q->captureStopped();
}

void DirectShowCaptureBackendPrivate::cleanup()
{
    const bool wasActive = active.exchange(false);
    q->m_generation.fetch_add(1);

    release(control);
    release(grabber);
    release(nullRenderer);
    release(grabberFilter);
    release(source);
    release(graph);

    if (callback) {
        callback->Release();
        callback = nullptr;
    }

    if (hasConnectedType) {
        freeMediaTypeContents(&connectedType);
        connectedType = {};
        hasConnectedType = false;
    }

    if (hasSourceType) {
        freeMediaTypeContents(&sourceType);
        sourceType = {};
        hasSourceType = false;
    }

    if (comInitialized) {
        CoUninitialize();
        comInitialized = false;
    }

    {
        QMutexLocker locker(&mutex);
        devicePath.clear();
        formatInfo = VideoFormatInfo();
        nativeFormats.clear();
        nativeControls.clear();
    }

    if (wasActive)
        emit q->captureStopped();
}

QString DirectShowCaptureBackendPrivate::activeDevicePath() const
{
    QMutexLocker locker(&mutex);
    return devicePath;
}

VideoFormatInfo DirectShowCaptureBackendPrivate::activeFormat() const
{
    QMutexLocker locker(&mutex);
    return formatInfo;
}

QList<VideoFormatInfo> DirectShowCaptureBackendPrivate::formats() const
{
    QMutexLocker locker(&mutex);
    return nativeFormats;
}

QList<VideoControlInfo> DirectShowCaptureBackendPrivate::controls() const
{
    QMutexLocker locker(&mutex);
    return nativeControls;
}

bool DirectShowCaptureBackendPrivate::setControl(const QString &id, int value,
                                                 bool automatic,
                                                 QString *error)
{
    if (!active.load() || !source) {
        if (error)
            *error = QStringLiteral("La cámara DirectShow no está activa.");
        return false;
    }

    VideoControlInfo control;
    {
        QMutexLocker locker(&mutex);
        for (const VideoControlInfo &candidate : nativeControls) {
            if (candidate.id == id) {
                control = candidate;
                break;
            }
        }
    }

    if (control.id.isEmpty()) {
        if (error)
            *error = QStringLiteral("El control seleccionado no existe.");
        return false;
    }

    if (control.readOnly) {
        if (error)
            *error = QStringLiteral("Ese control es de solo lectura.");
        return false;
    }

    if (automatic && !control.autoSupported) {
        if (error)
            *error = QStringLiteral("Ese control no admite modo automático.");
        return false;
    }

    const int clamped = qBound(control.minimum, value, control.maximum);
    long flags = 0;
    HRESULT result = E_FAIL;

    if (control.kind == VideoControlInfo::VideoProcAmp) {
        flags = automatic ? VideoProcAmp_Flags_Auto
                          : VideoProcAmp_Flags_Manual;

        IAMVideoProcAmp *procAmp = nullptr;
        if (SUCCEEDED(source->QueryInterface(
                IID_IAMVideoProcAmp,
                reinterpret_cast<void **>(&procAmp)))
            && procAmp) {
            result = procAmp->Set(control.property, clamped, flags);

            long current = clamped;
            long currentFlags = flags;
            if (SUCCEEDED(procAmp->Get(control.property, &current,
                                       &currentFlags))) {
                control.currentValue = static_cast<int>(current);
                control.automatic =
                    (currentFlags & VideoProcAmp_Flags_Auto) != 0;
            }

            procAmp->Release();
        }
    } else {
        flags = automatic ? CameraControl_Flags_Auto
                          : CameraControl_Flags_Manual;

        IAMCameraControl *camera = nullptr;
        if (SUCCEEDED(source->QueryInterface(
                IID_IAMCameraControl,
                reinterpret_cast<void **>(&camera)))
            && camera) {
            result = camera->Set(control.property, clamped, flags);

            long current = clamped;
            long currentFlags = flags;
            if (SUCCEEDED(camera->Get(control.property, &current,
                                      &currentFlags))) {
                control.currentValue = static_cast<int>(current);
                control.automatic =
                    (currentFlags & CameraControl_Flags_Auto) != 0;
            }

            camera->Release();
        }
    }

    if (FAILED(result)) {
        if (error) {
            *error = QStringLiteral("La cámara rechazó el control (%1).")
                         .arg(hresultText(result));
        }
        return false;
    }

    {
        QMutexLocker locker(&mutex);
        for (VideoControlInfo &candidate : nativeControls) {
            if (candidate.id == control.id) {
                candidate.currentValue = control.currentValue;
                candidate.automatic = control.automatic;
                break;
            }
        }
    }

    return true;
}

void DirectShowCaptureBackendPrivate::onSample(IMediaSample *sample)
{
    if (!active.load() || !sample)
        return;

    // Si la interfaz no puede consumir el ritmo de la camara, se descartan
    // muestras antes de convertir, no se acumulan imagenes sin limite.
    if (q->m_pendingFrames.load() >= 2)
        return;

    BYTE *buffer = nullptr;
    if (FAILED(sample->GetPointer(&buffer)) || !buffer)
        return;

    const long length = sample->GetSize();
    if (length <= 0)
        return;

    AM_MEDIA_TYPE *sampleType = nullptr;
    sample->GetMediaType(&sampleType);

    const AM_MEDIA_TYPE *type = sampleType;
    if (!type && hasConnectedType)
        type = &connectedType;
    if (!type && hasSourceType)
        type = &sourceType;

    if (!type) {
        freeMediaType(sampleType);
        return;
    }

    const VideoTypeInfo info = videoTypeInfo(*type);
    if (info.width <= 0 || info.height <= 0) {
        freeMediaType(sampleType);
        return;
    }

    QImage image;

    if (info.pixelFormat == QStringLiteral("MJPEG")) {
        image = QImage::fromData(buffer, static_cast<int>(length), "JPG");
    } else if (info.pixelFormat == QStringLiteral("YUY2")) {
        image = imageFromYuy2(buffer, info.width, info.height,
                              static_cast<int>(length));
    } else if (info.pixelFormat == QStringLiteral("UYVY")) {
        image = imageFromUyvy(buffer, info.width, info.height,
                              static_cast<int>(length));
    } else if (info.pixelFormat == QStringLiteral("NV12")) {
        image = imageFromNv12(buffer, info.width, info.height,
                              static_cast<int>(length));
    } else if (info.pixelFormat == QStringLiteral("RGB24")) {
        const int stride = ((info.width * 24 + 31) / 32) * 4;
        if (length >= stride * info.height) {
            image = QImage(buffer, info.width, info.height, stride,
                           QImage::Format_BGR888)
                        .copy();
            if (info.bottomUp)
                image = image.mirrored(false, true);
        }
    } else if (info.pixelFormat == QStringLiteral("RGB32")) {
        const int stride = info.width * 4;
        if (length >= stride * info.height) {
            image = QImage(buffer, info.width, info.height, stride,
                           QImage::Format_RGB32)
                        .copy();
            if (info.bottomUp)
                image = image.mirrored(false, true);
        }
    }

    if (image.isNull()) {
        freeMediaType(sampleType);
        return;
    }

    freeMediaType(sampleType);

    const quint64 generation = q->m_generation.load();
    q->m_pendingFrames.fetch_add(1);
    QMetaObject::invokeMethod(
        q, [owner = q, image, generation]() {
            owner->deliverFrame(image, generation);
        }, Qt::QueuedConnection);
}

DirectShowCaptureBackend::DirectShowCaptureBackend(QObject *parent)
    : IVideoCaptureBackend(parent),
      d(std::make_unique<DirectShowCaptureBackendPrivate>(this))
{
}

DirectShowCaptureBackend::~DirectShowCaptureBackend()
{
    if (d)
        d->stop();
}

QString DirectShowCaptureBackend::name() const
{
    return QStringLiteral("DirectShow");
}

bool DirectShowCaptureBackend::start(const QString &devicePath,
                                     const VideoFormatInfo &format,
                                     QString *error)
{
    return d && d->start(devicePath, format, error);
}

void DirectShowCaptureBackend::stop()
{
    if (d)
        d->stop();
}

bool DirectShowCaptureBackend::isActive() const
{
    return d && d->isActive();
}

QString DirectShowCaptureBackend::activeDevicePath() const
{
    return d ? d->activeDevicePath() : QString();
}

VideoFormatInfo DirectShowCaptureBackend::activeFormat() const
{
    return d ? d->activeFormat() : VideoFormatInfo();
}

QList<VideoFormatInfo> DirectShowCaptureBackend::formats() const
{
    return d ? d->formats() : QList<VideoFormatInfo>();
}

QList<VideoControlInfo> DirectShowCaptureBackend::controls() const
{
    return d ? d->controls() : QList<VideoControlInfo>();
}

bool DirectShowCaptureBackend::setControl(const QString &id, int value,
                                          bool automatic, QString *error)
{
    return d && d->setControl(id, value, automatic, error);
}

void DirectShowCaptureBackend::deliverFrame(const QImage &image,
                                           quint64 generation)
{
    m_pendingFrames.fetch_sub(1);
    if (generation != m_generation.load() || !isActive())
        return;
    emit frameReady(image);
}
