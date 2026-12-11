#include "../Osci/LeCroyClass.h"

#include <QDeadlineTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QtEndian>

#include <future>

namespace
{
QByteArray frame(quint8 operation, quint8 sequence, const QByteArray &payload)
{
    QByteArray result(8, '\0');
    result[0] = static_cast<char>(operation);
    result[1] = 1;
    result[2] = static_cast<char>(sequence);
    qToBigEndian(static_cast<quint32>(payload.size()), result.data() + 4);
    return result + payload;
}

QByteArray receive(QTcpSocket &socket, qsizetype size)
{
    QByteArray bytes;
    const QDeadlineTimer deadline(3000);
    while (bytes.size() < size && !deadline.hasExpired())
    {
        if (!socket.bytesAvailable() &&
            !socket.waitForReadyRead(static_cast<int>(deadline.remainingTime())))
            break;
        bytes += socket.read(size - bytes.size());
    }
    return bytes;
}
}

class VicpTransportTests : public QObject
{
    Q_OBJECT

private slots:
    void sendsCommandsAndReadsSplitTextAndBinaryReplies()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));

        const auto port = server.serverPort();
        auto client = std::async(std::launch::async, [port] {
            LeCroy scope;
            if (!scope.Connect(QStringLiteral("127.0.0.1"), port) ||
                !scope.write(QStringLiteral("COMM_HEADER SHORT")))
                return std::pair<QStringList, QByteArray>{};

            const auto states = scope.ReadState({QStringLiteral("A?;"), QStringLiteral("B?;"),
                                                 QStringLiteral("C?")});
            return std::make_pair(states, scope.readbin(QStringLiteral("C1:WaveForm? ALL")));
        });

        QVERIFY(server.waitForNewConnection(3000));
        auto &peer = *server.nextPendingConnection();
        const QByteArray setup = frame(0x81, 1, "COMM_HEADER SHORT");
        QCOMPARE(receive(peer, setup.size()), setup);
        const QByteArray query = frame(0x81, 2, "A?;B?;C?");
        QCOMPARE(receive(peer, query.size()), query);

        const QByteArray first = frame(0x80, 2, "VBS 1;V");
        QCOMPARE(peer.write(first.left(3)), 3);
        peer.flush();
        QTest::qWait(20);
        peer.write(first.mid(3) + frame(0x09, 0, {}) + frame(0x81, 2, "BS 2;VBS 3\r\n"));
        peer.flush();

        const QByteArray waveQuery = frame(0x81, 3, "C1:WaveForm? ALL");
        QCOMPARE(receive(peer, waveQuery.size()), waveQuery);
        const QByteArray wave = QByteArray::fromHex("2300000aff80") + QByteArray(2 * 1024 * 1024, '\0');
        // Legacy scopes can return sequence zero. The final block contains no sample data.
        peer.write(frame(0x80, 0, wave.left(3)) + frame(0x80, 0, wave.mid(3)) + frame(0x81, 0, {}));
        const QDeadlineTimer deadline(3000);
        while (peer.bytesToWrite() > 0 && !deadline.hasExpired())
            QVERIFY(peer.waitForBytesWritten(static_cast<int>(deadline.remainingTime())));
        QCOMPARE(peer.bytesToWrite(), 0);

        const auto result = client.get();
        QCOMPARE(result.first, (QStringList{"1", "2", "3"}));
        QCOMPARE(result.second, wave);
    }

    void rejectsIncompleteOrInvalidReplies_data()
    {
        QTest::addColumn<QByteArray>("reply");
        QTest::addColumn<bool>("disconnectPeer");
        QTest::addColumn<QString>("expectedReason");

        QByteArray oversized = frame(0x81, 1, {});
        qToBigEndian(quint32(220000001), oversized.data() + 4);
        QByteArray badVersion = frame(0x81, 1, {});
        badVersion[1] = 2;
        QTest::newRow("oversized") << oversized << false << QStringLiteral("size limit");
        QTest::newRow("bad-version") << badVersion << false << QStringLiteral("header");
        QTest::newRow("partial-and-disconnect")
            << frame(0x81, 1, "ABCDEF").left(10) << true << QString();
        QTest::newRow("partial-without-eoi")
            << frame(0x80, 1, "abc") << false << QString();
    }

    void rejectsIncompleteOrInvalidReplies()
    {
        QFETCH(QByteArray, reply);
        QFETCH(bool, disconnectPeer);
        QFETCH(QString, expectedReason);
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));

        const auto port = server.serverPort();
        auto client = std::async(std::launch::async, [port] {
            LeCroy scope;
            if (!scope.Connect(QStringLiteral("127.0.0.1"), port))
                return QString();
            if (!scope.readbin(QStringLiteral("C1:WaveForm? ALL")).isEmpty() ||
                scope.write(QStringLiteral("COMM_HEADER SHORT")))
                return QString();
            return scope.ErrorString();
        });

        QVERIFY(server.waitForNewConnection(3000));
        auto &peer = *server.nextPendingConnection();
        const QByteArray query = frame(0x81, 1, "C1:WaveForm? ALL");
        QCOMPARE(receive(peer, query.size()), query);
        peer.write(reply);
        peer.flush();
        if (disconnectPeer)
            peer.disconnectFromHost();

        const QString error = client.get();
        QVERIFY(!error.isEmpty());
        QVERIFY(error.contains(expectedReason));
    }
};

QTEST_GUILESS_MAIN(VicpTransportTests)
#include "VicpTransportTests.moc"
