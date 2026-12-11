/***************************************************************************
**                                                                        **
**  LeCroy Plugin for LabAnlyser, control&visualize data of LeCroy Scopes.**
**  Copyright (C) 2015-2021 Andreas Hoffmann                              **
**                                                                        **
**  LeCroy Plugin is free software: you can redistribute it and/or modify **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
**  This program is distributed in the hope that it will be useful,       **
**  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
**  GNU General Public License for more details.                          **
**                                                                        **
**  You should have received a copy of the GNU General Public License     **
**  along with this program.  If not, see http://www.gnu.org/licenses/.   **
**                                                                        **
****************************************************************************
****************************************************************************/

#pragma once

#include <QMutex>
#include <QSet>
#include <QTimer>
#include <QWaitCondition>
#include <map>

#include "DataType/datastorage.h"
#include "Messenger/messengerclass.h"
#include "Osci/LeCroyClass.h"

// The legacy host can synchronously ask for symbols during project loading.
// Keep the published descriptors separate from the live worker data.
class ScopeSymbols
{
public:
    void Publish(const std::map<QString, DataStorage> &data);
    InterfaceData *Find(const QString &id);
    void Close();

private:
    QMutex mutex;
    QWaitCondition changed;
    std::map<QString, InterfaceData> published;
    bool ready = false;
    bool closed = false;
};

class WorkClass : public QObject
{
    Q_OBJECT

public:
    WorkClass(QString deviceName, ScopeSymbols &symbols);
    MessengerClass *GetMessenger() { return &messenger; }

signals:
    void MessageSender(const QString &command, const QString &id, InterfaceData data);

public slots:
    void MessageReceiver(const QString &command, const QString &id, InterfaceData data);

private:
    void Load(const QString &path);
    void Poll();
    void Fail(const QString &reason);
    void ParseSetCommand(const QString &id, InterfaceData &data);
    bool WritePendingSettings();
    void ReadSettings();
    void ReadChannels();

    const QString name;
    ScopeSymbols &symbols;
    MessengerClass messenger;
    QTimer pollTimer;
    LeCroy scope;
    std::map<QString, DataStorage> data;
    QList<QPair<QString, InterfaceData>> pendingSettings;
    QStringList stateIds;
    QStringList stateRequests;
    QMap<QString, QString> setCommands;
    QSet<QString> optionalIds;
    QMap<QString, QString> actionCommands;
    QString lastTriggerMode;
    bool loaded = false;
    bool readStreams = false;
    bool calibrate = false;
};
