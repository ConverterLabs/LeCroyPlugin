QT = core network testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app

SOURCES += VicpTransportTests.cpp ../Osci/LeCroyClass.cpp
HEADERS += ../Osci/LeCroyClass.h
