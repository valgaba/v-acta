# -----------------------------------------------------------------------------
# Prueba automatica del motor de grabacion
#
# Compila las clases reales de grabacion (codificador, audio y recuperacion)
# en un ejecutable de consola para verificar el contenedor, el cierre, la
# tolerancia a cortes y la recuperacion sin depender de la camara ni de la
# interfaz. Se compila aparte del proyecto principal.
# -----------------------------------------------------------------------------

QT += core gui multimedia

TEMPLATE = app
TARGET = recording-selftest
CONFIG += console c++17
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/../../src

SOURCES += \
    main.cpp \
    ../../src/recording/ffmpegencoder.cpp \
    ../../src/recording/audiorecorder.cpp \
    ../../src/recording/recordingrecovery.cpp

HEADERS += \
    ../../src/recording/ffmpegencoder.h \
    ../../src/recording/audiorecorder.h \
    ../../src/recording/recordingrecovery.h \
    ../../src/recording/processwaiter.h

DESTDIR = $$OUT_PWD
