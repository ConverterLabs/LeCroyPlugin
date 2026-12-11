#***************************************************************************
#*                                                                        **
#*  LeCroy Plugin for LabAnlyser, control&visualize data of LeCroy Scopes.**
#*  Copyright (C) 2015-2021 Andreas Hoffmann                              **
#*                                                                        **
#*  LeCroy Plugin is free software: you can redistribute it and/or modify **
#*  it under the terms of the GNU General Public License as published by  **
#*  the Free Software Foundation, either version 3 of the License, or     **
#*  (at your option) any later version.                                   **
#*                                                                        **
#*  This program is distributed in the hope that it will be useful,       **
#*  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
#*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
#*  GNU General Public License for more details.                          **
#*                                                                        **
#*  You should have received a copy of the GNU General Public License     **
#*  along with this program.  If not, see http://www.gnu.org/licenses/.   **
#*                                                                        **
#**************************************************************************
#***************************************************************************/


QT       -= gui

TARGET = LeCroyPlugin
TEMPLATE = lib

CONFIG         += plugin c++17
QT             += widgets network

CONFIG(debug, debug|release) {
    OBJECTS_DIR = $$OUT_PWD/objects/debug
    MOC_DIR = $$OUT_PWD/generated/debug
    DESTDIR = $$OUT_PWD/bin/debug
} else {
    OBJECTS_DIR = $$OUT_PWD/objects/release
    MOC_DIR = $$OUT_PWD/generated/release
    DESTDIR = $$OUT_PWD/bin/release
}

LABANALYSER_PLUGINS = $$PWD/../LabAnalyser/src/plugins
INCLUDEPATH += $$LABANALYSER_PLUGINS

DEFINES +=  LeCroyPlugin_LIBRARY
DEFINES +=  WIN32_LEAN_AND_MEAN

SOURCES +=\
            $$LABANALYSER_PLUGINS/InterfaceDataType.cpp \
            DataType/datastorage.cpp \
            LeCroyPlugin.cpp \
            LoadSave/XmlReader.cpp \
            Messenger/messengerclass.cpp \
            Osci/readoscichannel.cpp \
            Osci/WaveformDecoder.cpp \
            Symbols/createsymbols.cpp \
            worker.cpp \
            Osci/LeCroyClass.cpp

HEADERS += \
            $$LABANALYSER_PLUGINS/platforminterface.h \
            $$LABANALYSER_PLUGINS/InterfaceDataType.h \
            DataType/datastorage.h \
            LeCroyPlugin.h \
            LoadSave/XmlReader.h \
            Messenger/messengerclass.h \
            Osci/readoscichannel.h \
            Osci/WaveformDecoder.h \
            Symbols/createsymbols.h \
            worker.h \
            Osci/LeCroyClass.h



TARGET          = $$qtLibraryTarget(LeCroyPlugin)

#QMAKE_CXXFLAGS_RELEASE += -O1
QMAKE_CXXFLAGS_RELEASE -= -O
QMAKE_CXXFLAGS_RELEASE -= -O1
QMAKE_CXXFLAGS_RELEASE += -O3
