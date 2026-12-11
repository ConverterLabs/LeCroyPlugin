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

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <memory>

class QDeadlineTimer;
class QTcpSocket;

// One VICP session, used exclusively by the scope worker thread.
class LeCroy
{
public:
    LeCroy();
    ~LeCroy();
    bool Connect(const QString &host, quint16 port = 1861);
    void Calibrate();
    void CloseConnection();
    QString ErrorString() const;

    QStringList ReadState(const QStringList &commands);
    bool write(const QString &command);
    QByteArray readbin(const QString &command);
    QStringList CheckStates(const QStringList &commands);

private:
    QStringList ReadText(const QString &command, int timeoutMs);
    QByteArray Query(const QString &command, qsizetype limit, int timeoutMs, int idleTimeoutMs);
    bool ReadBytes(QByteArray &output, qsizetype count, const QDeadlineTimer &deadline,
                   int idleTimeoutMs);
    bool WaitForData(const QDeadlineTimer &deadline, int idleTimeoutMs);
    bool Fail(const QString &reason);

    std::unique_ptr<QTcpSocket> socket;
    QString error;
    quint8 sequence = 0;
};

