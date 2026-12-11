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

#include "LeCroyClass.h"

#include <QDeadlineTimer>
#include <QNetworkProxy>
#include <QTcpSocket>
#include <QThread>
#include <QtEndian>

#include <algorithm>
#include <limits>

namespace
{
// VICP header layout: operation, version, sequence, reserved, big-endian size.
// See Teledyne LeCroy's MAUI Remote Control and Automation Manual, "VICP Headers".
constexpr qsizetype HeaderSize = 8;
constexpr char Version = 1;
constexpr quint8 Data = 0x80;
constexpr quint8 ServiceRequest = 0x08;
constexpr quint8 EndOfMessage = 0x01;
constexpr int IoTimeoutMs = 2000;
constexpr int CancellationCheckMs = 100;
constexpr int CalibrationTimeoutMs = 15000;
constexpr int WaveformTimeoutMs = 30000;
constexpr qsizetype MaxTextBytes = 1024 * 1024;
constexpr qsizetype MaxWaveformBytes = 220000000;
constexpr qsizetype ReadChunkBytes = 64 * 1024;
}

LeCroy::LeCroy() = default;
LeCroy::~LeCroy() = default;

bool LeCroy::Connect(const QString &host, quint16 port)
{
    CloseConnection();
    error.clear();
    sequence = 0;

    // Construct the socket here so it lives in the worker thread, not in the GUI thread.
    socket = std::make_unique<QTcpSocket>();
    socket->setProxy(QNetworkProxy::NoProxy);
    socket->setReadBufferSize(MaxTextBytes);
    socket->connectToHost(host.trimmed(), port);
    if (socket->state() != QAbstractSocket::ConnectedState &&
        !socket->waitForConnected(IoTimeoutMs))
        return Fail(socket->errorString());

    socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    return true;
}

void LeCroy::CloseConnection()
{
    socket.reset();
}

QString LeCroy::ErrorString() const
{
    return error;
}

bool LeCroy::Fail(const QString &reason)
{
    error = reason;
    // After an incomplete message its remaining bytes cannot be treated as a new reply.
    CloseConnection();
    return false;
}

bool LeCroy::write(const QString &command)
{
    if (!socket)
        return false;
    if (QThread::currentThread()->isInterruptionRequested())
        return Fail(QStringLiteral("VICP request cancelled"));

    const QByteArray payload = command.toUtf8();
    if (payload.size() > std::numeric_limits<quint32>::max())
        return Fail(QStringLiteral("VICP command is too large"));

    sequence = sequence == 255 ? 1 : sequence + 1;
    QByteArray frame(HeaderSize, '\0');
    frame[0] = static_cast<char>(Data | EndOfMessage);
    frame[1] = Version;
    frame[2] = static_cast<char>(sequence);
    qToBigEndian(static_cast<quint32>(payload.size()), frame.data() + 4);
    frame.append(payload);
    if (socket->write(frame) != frame.size())
        return Fail(socket->errorString());

    const QDeadlineTimer deadline(IoTimeoutMs);
    while (socket->bytesToWrite() > 0)
    {
        if (deadline.hasExpired())
            return Fail(QStringLiteral("VICP send timed out"));
        if (!socket->waitForBytesWritten(static_cast<int>(deadline.remainingTime())))
            return Fail(socket->errorString());
    }
    return true;
}

bool LeCroy::ReadBytes(QByteArray &output, qsizetype count, const QDeadlineTimer &deadline,
                       int idleTimeoutMs)
{
    while (count > 0)
    {
        if (!WaitForData(deadline, idleTimeoutMs))
            return false;

        const QByteArray chunk = socket->read(std::min(count, ReadChunkBytes));
        if (chunk.isEmpty())
            return Fail(QStringLiteral("VICP connection closed during response"));
        output.append(chunk);
        count -= chunk.size();
    }
    return true;
}

bool LeCroy::WaitForData(const QDeadlineTimer &deadline, int idleTimeoutMs)
{
    const QDeadlineTimer idleDeadline(idleTimeoutMs);
    for (;;)
    {
        if (QThread::currentThread()->isInterruptionRequested())
            return Fail(QStringLiteral("VICP response cancelled"));
        const qint64 timeLeft = std::min(deadline.remainingTime(), idleDeadline.remainingTime());
        if (timeLeft == 0)
            return Fail(QStringLiteral("VICP response timed out"));
        if (socket->bytesAvailable() > 0)
            return true;

        socket->waitForReadyRead(static_cast<int>(std::min<qint64>(timeLeft, CancellationCheckMs)));
        if (!socket->bytesAvailable() && socket->state() != QAbstractSocket::ConnectedState)
            return Fail(socket->errorString());
    }
}

QByteArray LeCroy::Query(const QString &command, qsizetype limit, int timeoutMs, int idleTimeoutMs)
{
    if (!write(command))
        return {};

    const QDeadlineTimer deadline(timeoutMs);
    QByteArray reply;
    QByteArray header;
    header.reserve(HeaderSize);
    for (;;)
    {
        header.resize(0);
        if (!ReadBytes(header, HeaderSize, deadline, idleTimeoutMs))
            return {};

        const auto operation = static_cast<quint8>(header[0]);
        const quint32 count = qFromBigEndian<quint32>(header.constData() + 4);
        const bool hasData = operation & Data;
        if (header[1] != Version || (!hasData && count != 0))
        {
            Fail(QStringLiteral("Invalid VICP response header"));
            return {};
        }
        if (count > limit - reply.size())
        {
            Fail(QStringLiteral("VICP response exceeds the size limit"));
            return {};
        }
        if (!ReadBytes(reply, count, deadline, idleTimeoutMs))
            return {};

        // Older scopes do not echo the sequence. Requests are serialized and a
        // failed transfer closes the session, so no replies are left outstanding.
        const bool serviceRequest = !hasData && (operation & ServiceRequest);
        if (!serviceRequest && (operation & EndOfMessage) && (hasData || !reply.isEmpty()))
            return reply;
    }
}

QStringList LeCroy::ReadText(const QString &command, int timeoutMs)
{
    const QByteArray reply = Query(command, MaxTextBytes, timeoutMs, timeoutMs);
    if (!error.isEmpty())
        return {};
    return QString::fromLocal8Bit(reply).trimmed().split(';');
}

void LeCroy::Calibrate()
{
    ReadText(QStringLiteral("*CAL?"), CalibrationTimeoutMs);
}

QStringList LeCroy::CheckStates(const QStringList &commands)
{
    QStringList unsupported;
    for (const QString &command : commands)
    {
        const QStringList answers = ReadText(command, IoTimeoutMs);
        if (answers.isEmpty())
            break;
        const auto &reply = answers.first();
        if (reply.contains("doesn't support this property or method", Qt::CaseInsensitive) ||
            reply.contains("does not support this property or method", Qt::CaseInsensitive) ||
            reply.startsWith("VBS Object required", Qt::CaseInsensitive))
            unsupported.append(command);
    }
    return unsupported;
}

QStringList LeCroy::ReadState(const QStringList &commands)
{
    if (commands.isEmpty())
        return {};

    QStringList answers = ReadText(commands.join(QString()), IoTimeoutMs);
    if (answers.size() == commands.size() + 1 && answers.last().trimmed().isEmpty())
        answers.removeLast();
    for (QString &answer : answers)
    {
        answer = answer.trimmed();
        if (answer.startsWith("VBS ", Qt::CaseInsensitive))
            answer = answer.mid(4).trimmed();
    }
    return answers;
}

QByteArray LeCroy::readbin(const QString &command)
{
    return Query(command, MaxWaveformBytes, WaveformTimeoutMs, IoTimeoutMs);
}
