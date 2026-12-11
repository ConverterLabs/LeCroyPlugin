QT = widgets network testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app

LABANALYSER_PLUGINS = $$PWD/../../LabAnalyser/src/plugins
INCLUDEPATH += $$LABANALYSER_PLUGINS
SOURCES += PluginLifecycleTests.cpp $$LABANALYSER_PLUGINS/InterfaceDataType.cpp
