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

#include "XmlReader.h"

#include <utility>

XmlReader::XmlReader(QObject *parent, MessengerClass &messenger, std::map<QString, DataStorage> &data,
                     QString deviceName, QStringList &stateIds, QStringList &stateRequests,
                     QMap<QString, QString> &setCommands, QSet<QString> &optionalIds,
                     QMap<QString, QString> &actionCommands)
    : QObject(parent), DeviceName(std::move(deviceName)), Messenger(messenger), StateIds(stateIds),
      StateRequests(stateRequests), StateSetCommands(setCommands), OptionalIds(optionalIds),
      ActionCommands(actionCommands), m_data(data)
{
}

bool XmlReader::read(QString path)
{
    QFile file(path);
    if (!file.open(QFile::ReadOnly | QFile::Text))
    {
        Messenger.Error("Error reading " + path + ": " + file.errorString());
        return true;
    }

    reader.setDevice(&file);
    if (reader.readNextStartElement())
    {
        if (reader.name() == QStringLiteral("LEDevice"))
            readLEDevice();
        else
            reader.raiseError(tr("Not a Parameter file!"));
    }
    while (!reader.atEnd())
        reader.readNext();

    if (reader.hasError() || IP.isEmpty())
    {
        Messenger.Error("Error parsing " + path + ": " +
                        (reader.hasError() ? reader.errorString() : QStringLiteral("IP tag not found")));
        return true;
    }
    return false;
}

void XmlReader::readLEDevice()
{
    while (reader.readNextStartElement())
    {
        if (reader.name() == QStringLiteral("Connection"))
        {
            IP = reader.attributes().value("IP").trimmed().toString();
            reader.skipCurrentElement();
        }
        else if (reader.name() == QStringLiteral("Visa"))
            readVisa();
        else
            reader.skipCurrentElement();
    }
}

void XmlReader::readVisa()
{
    while (reader.readNextStartElement())
    {
        if (reader.name() == QStringLiteral("Connection"))
            readVisaConnection();
        else
            reader.skipCurrentElement();
    }
}

void XmlReader::readVisaConnection()
{
    const auto attributes = reader.attributes();
    const QString type = attributes.value("DataType").trimmed().toString().toLower();
    const QString flag = attributes.value("Flag").trimmed().toString().toLower();
    const bool optional = attributes.value("Optional").compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
    QString id;
    QString command;
    QStringList choices;
    while (reader.readNextStartElement())
    {
        if (reader.name() == QStringLiteral("ID"))
            id = reader.readElementText().trimmed();
        else if (reader.name() == QStringLiteral("Command"))
            command = reader.readElementText().trimmed();
        else if (reader.name() == QStringLiteral("Selection") && type == "guiselection")
            choices.append(reader.readElementText().trimmed());
        else
            reader.skipCurrentElement();
    }
    if (reader.hasError())
        return;

    InterfaceData value;
    value.SetType(flag == "a" ? "State" : flag == "r" ? "Data" : "Parameter");
    if (type == "double")
        value.SetData(0.0);
    else if (type == "int")
        value.SetData(uint32_t{0});
    else if (type == "string")
        value.SetData(QStringLiteral(" "));
    else if (type == "boolean")
        value.SetData(false);
    else if (type == "guiselection" && !choices.isEmpty())
        value.SetData(GuiSelection(choices.first(), choices));
    else
    {
        reader.raiseError("Invalid data type or empty GuiSelection: " + type + " (" + id + ")");
        return;
    }

    if (id.isEmpty())
        return;
    id.prepend(DeviceName + "::");
    if (flag == "a")
    {
        if (type != "boolean" || command.isEmpty())
        {
            reader.raiseError("Action requires a boolean entry and a command: " + id);
            return;
        }
        ActionCommands[id] = "VBS '" + command + "'";
    }
    else
    {
        if (!command.isEmpty() && flag != "w")
        {
            StateRequests.append("VBS? 'Return =" + command + "'; ");
            StateIds.append(id);
            if (optional)
                OptionalIds.insert(id);
        }
        if (flag != "r" && (!command.isEmpty() || flag == "w"))
            StateSetCommands[id] = command.isEmpty() ? QStringLiteral(" ") : "VBS '" + command + "=";
    }
    m_data[id] = value;
    emit Messenger.MessageSender("publish", id, value);
}
