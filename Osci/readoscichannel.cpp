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

#include "readoscichannel.h"
#include "WaveformDecoder.h"

#include <boost/make_shared.hpp>
#include <utility>

ReadOsciChannel::ReadOsciChannel(QString deviceName, MessengerClass &messenger, LeCroy &scope,
                                 std::map<QString, DataStorage> &data)
    : m_data(data), DeviceName(std::move(deviceName)), Osci(scope), messenger(messenger)
{
}

bool ReadOsciChannel::ReadChannel(int channel)
{
    const QString name = "C" + QString::number(channel);
    const auto state = m_data.find(DeviceName + "::Channel::" + name + "::State");
    if (state == m_data.end())
        return true;
    const auto raw = state->second.GetDataRaw();
    const auto enabled = boost::get<bool>(&raw);
    if (!enabled || !*enabled)
        return true;

    auto waveform = DecodeWaveform(Osci.readbin(name + ":WaveForm? ALL"));
    if (!waveform)
    {
        if (Osci.ErrorString().isEmpty())
            messenger.Error("Invalid or unsupported waveform from " + name);
        return false;
    }

    InterfaceData data;
    data.SetType("Data");
    data.SetData(DataPair(boost::make_shared<std::vector<double>>(std::move(waveform->time)),
                          boost::make_shared<std::vector<double>>(std::move(waveform->value))));
    const QString id = DeviceName + "::Buffered::" + name;
    m_data.at(id).SetDataRaw(data.GetDataRaw());
    emit messenger.MessageSender("set", id, data);
    return true;
}
