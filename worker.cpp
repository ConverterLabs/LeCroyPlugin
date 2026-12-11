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

#include "worker.h"
#include "LoadSave/XmlReader.h"
#include "Osci/readoscichannel.h"
#include "Symbols/createsymbols.h"

#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QThread>
#include <algorithm>
#include <utility>

namespace
{
constexpr int PollIntervalMs = 100;
constexpr int SymbolWaitMs = 3000;
constexpr qsizetype SettingsPerQuery = 16;
}

void ScopeSymbols::Publish(const std::map<QString, DataStorage> &data)
{
    const QMutexLocker lock(&mutex);
    if (closed || ready)
        return;

    for (const auto &[id, value] : data)
        published.emplace(id, static_cast<const InterfaceData &>(value));
    ready = true;
    changed.wakeAll();
}

InterfaceData *ScopeSymbols::Find(const QString &id)
{
    const QMutexLocker lock(&mutex);
    const QDeadlineTimer deadline(SymbolWaitMs);
    while (!ready && !closed && !deadline.hasExpired())
        changed.wait(&mutex, deadline);

    if (closed)
        return nullptr;
    const auto it = published.find(id);
    return it == published.end() ? nullptr : &it->second;
}

void ScopeSymbols::Close()
{
    const QMutexLocker lock(&mutex);
    closed = true;
    changed.wakeAll();
}

WorkClass::WorkClass(QString deviceName, ScopeSymbols &symbols)
    : name(std::move(deviceName)), symbols(symbols), messenger(this, name), pollTimer(this)
{
    pollTimer.setSingleShot(true);
    connect(&pollTimer, &QTimer::timeout, this, &WorkClass::Poll);
}

void WorkClass::Load(const QString &path)
{
    if (loaded)
        return;
    loaded = true;

    CreateSymbols publisher(this, name, data);
    XmlReader reader(this, messenger, data, name, stateIds, stateRequests, setCommands,
                     optionalIds, actionCommands);
    const bool parseFailed = reader.read(path);
    publisher.PublishParameters();
    if (parseFailed)
    {
        Fail({});
        return;
    }
    symbols.Publish(data);

    if (!scope.Connect(reader.GetIP()) ||
        !scope.write("Comm_ForMaT DEF9, WORD, BIN") ||
        !scope.write("Comm_HeaDeR SHORT") ||
        !scope.write("WaveForm_SetUp SP,1,NP,0,FP,0,SN,0"))
    {
        Fail("Scope connection (VICP): " + scope.ErrorString());
        return;
    }
    messenger.Info("Scope Connected");

    const auto unsupported = scope.CheckStates(stateRequests);
    bool requiredMissing = false;
    for (qsizetype i = stateRequests.size(); i-- > 0;)
    {
        if (!unsupported.contains(stateRequests[i]))
            continue;
        const QString id = stateIds[i];
        if (optionalIds.contains(id))
        {
            messenger.Info("Optional scope setting unavailable: " + id);
            setCommands.remove(id);
            stateIds.removeAt(i);
            stateRequests.removeAt(i);
        }
        else
        {
            messenger.Error("Scope command: " + stateRequests[i] + " not found!");
            requiredMissing = true;
        }
    }
    if (!scope.ErrorString().isEmpty())
        Fail("Scope connection (VICP): " + scope.ErrorString());
    else if (requiredMissing)
        Fail({});
    else
        pollTimer.start(0);
}

void WorkClass::Fail(const QString &reason)
{
    pollTimer.stop();
    scope.CloseConnection();
    symbols.Close();
    messenger.Error(reason);
    emit MessageSender("CloseProject", name, InterfaceData());
}

void WorkClass::Poll()
{
    if (thread()->isInterruptionRequested())
        return;

    QElapsedTimer cycle;
    cycle.start();
    if (WritePendingSettings())
    {
        ReadSettings();
        if (scope.ErrorString().isEmpty() && std::exchange(readStreams, false))
            ReadChannels();
        if (scope.ErrorString().isEmpty() && std::exchange(calibrate, false))
            scope.Calibrate();
    }

    if (!scope.ErrorString().isEmpty())
        Fail("Scope connection (VICP): " + scope.ErrorString());
    else
        pollTimer.start(static_cast<int>(std::max<qint64>(0, PollIntervalMs - cycle.elapsed())));
}

bool WorkClass::WritePendingSettings()
{
    auto pending = std::exchange(pendingSettings, {});
    for (auto &[id, value] : pending)
    {
        const auto action = actionCommands.constFind(id);
        if (action != actionCommands.cend())
        {
            if (!scope.write(*action))
                return false;
            continue;
        }

        auto &stored = data.at(id);
        if (value.GetDataRaw() == stored.GetData())
            continue;

        QString text = value.GetString();
        if (value.GetDataType() == "GuiSelection")
            text = "\"" + text + "\"";
        if (!scope.write(setCommands.value(id) + text + "'"))
            return false;
        stored.SetDataTimeOut(value.GetDataRaw(), id, &messenger);
    }
    return true;
}

void WorkClass::ReadSettings()
{
    for (qsizetype start = 0; start < stateRequests.size(); start += SettingsPerQuery)
    {
        const auto requests = stateRequests.mid(start, SettingsPerQuery);
        const auto states = scope.ReadState(requests);
        if (!scope.ErrorString().isEmpty())
            return;
        if (states.size() != requests.size())
        {
            messenger.Error("Error in Message Commands, please check the LAdev file!");
            continue;
        }

        for (qsizetype i = 0; i < states.size(); ++i)
        {
            const auto &id = stateIds[start + i];
            auto &stored = data.at(id);
            InterfaceData updated = stored;
            const auto &reply = states[i];
            if (updated.GetDataType() == "bool")
            {
                if (reply.compare("true", Qt::CaseInsensitive) == 0)
                    updated.SetData(true);
                else if (reply.compare("false", Qt::CaseInsensitive) == 0)
                    updated.SetData(false);
                else
                {
                    bool valid = false;
                    const int value = reply.toInt(&valid);
                    if (!valid)
                        continue;
                    updated.SetData(value != 0);
                }
            }
            else
                updated.SetDataKeepType(reply);
            if (updated.GetDataRaw() != stored.GetDataRaw())
            {
                stored.SetDataRaw(updated.GetDataRaw());
                emit MessageSender("set", id, updated);
            }
        }
    }

    const auto trigger = data.find(name + "::Trigger::Mode");
    if (trigger != data.end())
    {
        const QString mode = trigger->second.GetString();
        readStreams |= lastTriggerMode == "Single" && mode == "Stopped";
        lastTriggerMode = mode;
    }
}

void WorkClass::ReadChannels()
{
    ReadOsciChannel reader(name, messenger, scope, data);
    bool complete = true;
    for (int channel = 1; data.count(name + "::Channel::C" + QString::number(channel) + "::State"); ++channel)
    {
        if (thread()->isInterruptionRequested() || !scope.ErrorString().isEmpty())
            return;
        complete = reader.ReadChannel(channel) && complete;
    }
    if (!complete)
        return;

    const QString id = name + "::ChannelRead::Counter";
    auto &counter = data.at(id);
    counter.SetDataKeepType(counter.GetUInt32_tData() + 1);
    emit MessageSender("set", id, counter);
}

void WorkClass::ParseSetCommand(const QString &id, InterfaceData &value)
{
    const auto raw = value.GetDataRaw();
    const auto active = boost::get<bool>(&raw);
    if (setCommands.contains(id))
        pendingSettings.append({id, value});
    else if (active && *active)
    {
        if (actionCommands.contains(id))
            pendingSettings.append({id, value});
        else if (value.GetType() == "State" && id == name + "::ReadChannels")
            readStreams = true;
        else if (value.GetType() == "State" && id == name + "::Calibrate")
            calibrate = true;
    }
}

void WorkClass::MessageReceiver(const QString &command, const QString &id, InterfaceData value)
{
    if (thread()->isInterruptionRequested() || id.section("::", 0, 0) != name)
        return;

    if (command == "get")
    {
        const auto it = data.find(id);
        if (it != data.end())
        {
            InterfaceData current = it->second;
            current.SetDataRaw(it->second.GetData());
            emit MessageSender("set", id, current);
        }
    }
    else if (command == "load")
        Load(value.GetString());
    else if (command == "set")
        ParseSetCommand(id, value);
    else if (command != "LoadCustomData" && command != "save")
        emit MessageSender(command, id, value);
}
