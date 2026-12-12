# -----------------------------------------------------------------------------
# Prueba de grabacion completa (sin camara ni interfaz)
#
# Ejercita el RecordingController real: inicio, captura de audio del sistema,
# composicion de fotogramas, cierre, mezcla y verificacion del MP4 final.
# Se compila aparte del proyecto principal y se ejecuta con la plataforma
# "offscreen" de Qt.
# -----------------------------------------------------------------------------

QT += core gui widgets multimedia svg

TEMPLATE = app
TARGET = recording-e2e
CONFIG += console c++17
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/../../src

SOURCES += \
    main.cpp \
    ../../src/composition/compositionview.cpp \
    ../../src/composition/overlayitem.cpp \
    ../../src/composition/textoverlayitem.cpp \
    ../../src/composition/imageoverlayitem.cpp \
    ../../src/composition/clockoverlayitem.cpp \
    ../../src/core/SettingsManager.cpp \
    ../../src/capture/videoconfigurationservice.cpp \
    ../../src/recording/recordingcontroller.cpp \
    ../../src/recording/ffmpegencoder.cpp \
    ../../src/recording/audiorecorder.cpp \
    ../../src/recording/recordingdiagnostics.cpp \
    ../../src/recording/recordingrecovery.cpp

HEADERS += \
    ../../src/composition/compositionview.h \
    ../../src/composition/overlayitem.h \
    ../../src/composition/textoverlayitem.h \
    ../../src/composition/imageoverlayitem.h \
    ../../src/composition/clockoverlayitem.h \
    ../../src/core/SettingsManager.h \
    ../../src/capture/videoconfigurationservice.h \
    ../../src/recording/recordingcontroller.h \
    ../../src/recording/ffmpegencoder.h \
    ../../src/recording/audiorecorder.h \
    ../../src/recording/recordingdiagnostics.h \
    ../../src/recording/recordingrecovery.h \
    ../../src/recording/processwaiter.h

LIBS += -lpsapi

DESTDIR = $$OUT_PWD
