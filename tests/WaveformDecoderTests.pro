QT = core testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app

SOURCES += WaveformDecoderTests.cpp ../Osci/WaveformDecoder.cpp
HEADERS += ../Osci/WaveformDecoder.h
