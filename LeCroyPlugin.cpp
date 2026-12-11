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

#include "LeCroyPlugin.h"

#include <QThread>

LeCroyPlugin_Class::LeCroyPlugin_Class(QObject *messenger)
    : messenger(messenger)
{
    qRegisterMetaType<DataPair>("std::pair<boost::shared_ptr<std::vector<double>>, boost::shared_ptr<std::vector<double>>>");
    qRegisterMetaType<InterfaceData>("InterfaceData");
    connect(this, &QObject::objectNameChanged, this, &LeCroyPlugin_Class::Initialize);
}

LeCroyPlugin_Class::~LeCroyPlugin_Class()
{
    Stop();
    if (Worker)
        Worker->wait();
}

void LeCroyPlugin_Class::Initialize()
{
    if (Worker || closed || objectName().isEmpty())
        return;

    Worker = new QThread(this);
    auto *work = new WorkClass(objectName(), symbols);
    work->moveToThread(Worker);
    connect(Worker, &QThread::finished, work, &QObject::deleteLater);

    if (messenger)
    {
        incoming = connect(messenger, SIGNAL(MessageSender(QString,QString,InterfaceData)),
                           work, SLOT(MessageReceiver(QString,QString,InterfaceData)), Qt::QueuedConnection);
        outgoing = connect(work, SIGNAL(MessageSender(QString,QString,InterfaceData)),
                           messenger, SLOT(MessageReceiver(QString,QString,InterfaceData)), Qt::QueuedConnection);
        notifications = connect(work->GetMessenger(), SIGNAL(MessageSender(QString,QString,InterfaceData)),
                                messenger, SLOT(MessageReceiver(QString,QString,InterfaceData)), Qt::QueuedConnection);
    }

    Worker->start();
    InterfaceData info;
    info.SetData(QStringLiteral("LeCroy Plugin Loaded"));
    emit MessageSender("info", objectName(), info);
}

void LeCroyPlugin_Class::Stop()
{
    if (closed)
        return;

    closed = true;
    symbols.Close();
    QObject::disconnect(incoming);
    QObject::disconnect(outgoing);
    QObject::disconnect(notifications);
    if (Worker)
    {
        Worker->requestInterruption();
        Worker->quit();
    }
}

void LeCroyPlugin_Class::MessageReceiver(const QString &command, const QString &id, InterfaceData)
{
    if (command == "CloseProject" && id == objectName())
        Stop();
}

QObject *LeCroyPlugin_Class::GetObject()
{
    return this;
}

InterfaceData *LeCroyPlugin_Class::GetSymbol(const QString &id)
{
    return Worker ? symbols.Find(id) : nullptr;
}
