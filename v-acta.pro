# -----------------------------------------------------------------------------
# V-ACTA
# Captura, composicion y grabacion audiovisual
#
# Qt 6.7.0 · MinGW 64-bit · qmake
# -----------------------------------------------------------------------------

QT += core gui widgets multimedia svg

TEMPLATE = app
TARGET = v-acta
VERSION = 0.1.0

CONFIG += c++17 warn_on windows
CONFIG -= debug_and_release console app_bundle

DEFINES += VACTA_VERSION=\\\"$$VERSION\\\"

win32-g++ {
    QMAKE_CXXFLAGS += -finput-charset=UTF-8 -fexec-charset=UTF-8
}

# -----------------------------------------------------------------------------
# Organizacion de la compilacion
# -----------------------------------------------------------------------------

DESTDIR = "$$PWD/out/bin"
OBJECTS_DIR = "$$OUT_PWD/obj"
MOC_DIR = "$$OUT_PWD/moc"
RCC_DIR = "$$OUT_PWD/rcc"
UI_DIR = "$$OUT_PWD/ui"

INCLUDEPATH += "$$PWD/src"

# -----------------------------------------------------------------------------
# Fuentes
# -----------------------------------------------------------------------------

SOURCES += \
    src/main.cpp \
    src/mainwindow.cpp \
    src/capture/videocapture.cpp \
    src/capture/videodevicepropertiesservice.cpp \
    src/capture/videodevicesettingsstore.cpp \
    src/capture/videoconfigurationservice.cpp \
    src/capture/qtcapturebackend.cpp \
    src/capture/directshowcapturebackend.cpp \
    src/capture/videodevicemanager.cpp \
    src/composition/overlayitem.cpp \
    src/composition/textoverlayitem.cpp \
    src/composition/imageoverlayitem.cpp \
    src/composition/clockoverlayitem.cpp \
    src/composition/compositionview.cpp \
    src/core/ThemeLoader.cpp \
    src/core/SettingsManager.cpp \
    src/core/cpuusage.cpp \
    src/recording/ffmpegencoder.cpp \
    src/recording/audiorecorder.cpp \
    src/recording/recordingcontroller.cpp \
    src/recording/recordingdiagnostics.cpp \
    src/recording/recordingrecovery.cpp \
    src/recording/storageestimator.cpp \
    src/widgets/frame.cpp \
    src/widgets/button.cpp \
    src/widgets/label.cpp \
    src/widgets/panel.cpp \
    src/widgets/dialogframe.cpp \
    src/widgets/optionsdialog.cpp \
    src/widgets/aboutdialog.cpp \
    src/widgets/devicespanel.cpp \
    src/widgets/previewpanel.cpp \
    src/widgets/layerspanel.cpp \
    src/widgets/propertiespanel.cpp \
    src/widgets/levelmeter.cpp \
    src/widgets/vumeter.cpp \
    src/widgets/recordingpanel.cpp \
    src/widgets/videodevicepropertiesdialog.cpp \
    src/widgets/videodevicecontrolsdialog.cpp

HEADERS += \
    src/mainwindow.h \
    src/capture/videocapture.h \
    src/capture/videodeviceinfo.h \
    src/capture/videodevicepropertiesservice.h \
    src/capture/videodevicesettingsstore.h \
    src/capture/videoconfigurationservice.h \
    src/capture/ivideocapturebackend.h \
    src/capture/qtcapturebackend.h \
    src/capture/directshowcapturebackend.h \
    src/capture/videodevicemanager.h \
    src/composition/overlayitem.h \
    src/composition/textoverlayitem.h \
    src/composition/imageoverlayitem.h \
    src/composition/clockoverlayitem.h \
    src/composition/compositionview.h \
    src/core/ThemeLoader.h \
    src/core/SettingsManager.h \
    src/core/cpuusage.h \
    src/recording/ffmpegencoder.h \
    src/recording/audiorecorder.h \
    src/recording/recordingcontroller.h \
    src/recording/recordingdiagnostics.h \
    src/recording/recordingrecovery.h \
    src/recording/processwaiter.h \
    src/recording/storageestimator.h \
    src/widgets/frame.h \
    src/widgets/button.h \
    src/widgets/label.h \
    src/widgets/panel.h \
    src/widgets/dialogframe.h \
    src/widgets/optionsdialog.h \
    src/widgets/aboutdialog.h \
    src/widgets/devicespanel.h \
    src/widgets/previewpanel.h \
    src/widgets/layerspanel.h \
    src/widgets/propertiespanel.h \
    src/widgets/levelmeter.h \
    src/widgets/vumeter.h \
    src/widgets/recordingpanel.h \
    src/widgets/videodevicepropertiesdialog.h \
    src/widgets/videodevicecontrolsdialog.h

RESOURCES += \
    src/v-acta.qrc

win32:RC_FILE = v-acta.rc

win32:LIBS += -lpsapi -lstrmiids -lquartz -lole32 -loleaut32 -luuid

# -----------------------------------------------------------------------------
# Recursos de ejecucion
#
# Tras enlazar se copian la hoja de estilos y las herramientas a out/bin.
# Las fuentes de esos recursos viven en la raiz del proyecto y en tools/.
# -----------------------------------------------------------------------------

win32:QMAKE_POST_LINK += powershell.exe -NoProfile -ExecutionPolicy Bypass -File $$shell_quote($$shell_path($$PWD/prepare-runtime.ps1)) -RuntimeDirectory $$shell_quote($$shell_path($$PWD/out/bin)) -ProjectDirectory $$shell_quote($$shell_path($$PWD))

DISTFILES += \
    v-acta.qss \
    v-acta.rc \
    prepare-runtime.ps1 \
    README.md
