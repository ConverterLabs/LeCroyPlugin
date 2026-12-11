#include "platforminterface.h"

#include <QPluginLoader>
#include <QFile>
#include <QSet>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryFile>
#include <QTest>
#include <QThread>
#include <QtEndian>
#include <QXmlStreamReader>
#include <memory>

class Messenger : public QObject
{
    Q_OBJECT

signals:
    void MessageSender(const QString &command, const QString &id, InterfaceData data);
    void Received(const QString &command, const QString &id, InterfaceData data);

public slots:
    void MessageReceiver(const QString &command, const QString &id, InterfaceData data)
    {
        emit Received(command, id, data);
    }
};

namespace
{
bool sawMessage(const QSignalSpy &spy, const QString &command, const QString &id)
{
    for (const auto &message : spy)
    {
        if (message[0] == command && message[1] == id)
            return true;
    }
    return false;
}

QByteArray makeReply(char sequence, const QByteArray &text)
{
    QByteArray header(8, '\0');
    header[0] = static_cast<char>(0x81);
    header[1] = 1;
    header[2] = sequence;
    qToBigEndian(static_cast<quint32>(text.size()), header.data() + 4);
    return header + text;
}
}

class PluginLifecycleTests : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        const auto dll = qEnvironmentVariable("LECROY_TEST_PLUGIN");
        QVERIFY2(!dll.isEmpty(), "Set LECROY_TEST_PLUGIN to the absolute path of LeCroyPlugin.dll");
        loader.setFileName(dll);
        fabric = qobject_cast<Platform_Fabric *>(loader.instance());
        QVERIFY2(fabric, qPrintable(loader.errorString()));
        qRegisterMetaType<InterfaceData>("InterfaceData");
    }

    void closesUnconfiguredDeviceAndDoesNotStartItTwice()
    {
        Messenger messenger;
        std::unique_ptr<Platform_Interface> device(fabric->GetInterface(&messenger));
        QVERIFY(!device->GetSymbol("Scope::missing"));
        QObject *object = device->GetObject();
        object->setObjectName("Scope");
        object->setObjectName("Renamed scope");
        QCOMPARE(object->findChildren<QThread *>().size(), 1);
        auto *worker = object->findChild<QThread *>();
        device->MessageReceiver("CloseProject", "OtherScope", {});
        QVERIFY(worker->isRunning());
        device->MessageReceiver("CloseProject", "Renamed scope", {});
        QTRY_VERIFY(!worker->isRunning());
        QVERIFY(!device->GetSymbol("Scope::missing"));
    }

    void malformedSelectionReportsErrorAndCloses()
    {
        QTemporaryFile config;
        QVERIFY(config.open());
        const QByteArray xml = R"(<LEDevice><Connection IP="127.0.0.1"/>
            <Visa><Connection DataType="GuiSelection"><ID>Mode</ID><Command>app.Mode</Command>
            </Connection></Visa></LEDevice>)";
        QCOMPARE(config.write(xml), xml.size());
        config.close();

        Messenger messenger;
        QSignalSpy messages(&messenger, &Messenger::Received);
        std::unique_ptr<Platform_Interface> device(fabric->GetInterface(&messenger));
        device->GetObject()->setObjectName("Scope");
        InterfaceData path;
        path.SetData(config.fileName());
        emit messenger.MessageSender("load", "Scope", path);
        QTRY_VERIFY(sawMessage(messages, "error", "Scope"));
        QTRY_VERIFY(sawMessage(messages, "CloseProject", "Scope"));
        QVERIFY(!device->GetSymbol("Scope::Mode"));
    }

    void channelProfilesCoverTheirAnalogInputs_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<int>("channels");
        QTest::newRow("HDO4000") << QString("../ExamplePluginFiles/HDO4000Plugin.LAdev") << 4;
        QTest::newRow("HDO8000") << QString("../ExamplePluginFiles/HDO8000Plugin.LAdev") << 8;
    }

    void channelProfilesCoverTheirAnalogInputs()
    {
        QFETCH(QString, file);
        QFETCH(int, channels);
        QFile profile(QFINDTESTDATA(file.toUtf8().constData()));
        QVERIFY(profile.open(QIODevice::ReadOnly));
        QXmlStreamReader xml(&profile);
        QSet<QString> ids;
        QString id;
        QStringList triggerSources;
        while (!xml.atEnd())
        {
            xml.readNext();
            if (!xml.isStartElement())
                continue;
            if (xml.name() == QStringLiteral("ID"))
            {
                id = xml.readElementText();
                QVERIFY2(!ids.contains(id), qPrintable(id));
                ids.insert(id);
            }
            else if (xml.name() == QStringLiteral("Selection") && id == "Trigger::Channel")
                triggerSources.append(xml.readElementText());
        }
        QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
        for (int channel = 1; channel <= channels; ++channel)
        {
            const QString input = "C" + QString::number(channel);
            for (const char *control : {"State", "Invert", "Scale", "Coupling", "Bandwidth", "Offset"})
                QVERIFY(ids.contains("Channel::" + input + "::" + control));
            QVERIFY(ids.contains("Trigger::" + input + "::Level"));
            QVERIFY(triggerSources.contains(input));
        }
        QCOMPARE(triggerSources.size(), channels + 2);
        QVERIFY(!ids.contains("Channel::C" + QString::number(channels + 1) + "::State"));
    }

    void loadsDeviceAndPollsTwoSettingsOverVicp()
    {
        QTcpServer server;
        if (!server.listen(QHostAddress::LocalHost, 1861))
            QSKIP("VICP test port 1861 unavailable");
        QByteArray received;
        QStringList commands;
        bool stallPolling = false;
        bool pollWaitingForReply = false;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *peer = server.nextPendingConnection();
            connect(peer, &QTcpSocket::readyRead, &server, [&, peer] {
                received += peer->readAll();
                while (received.size() >= 8)
                {
                    const auto size = qFromBigEndian<quint32>(received.constData() + 4);
                    if (received.size() - 8 < size)
                        return;
                    const auto command = received.mid(8, size);
                    const char sequence = received.at(2);
                    received.remove(0, 8 + size);
                    commands.append(QString::fromLatin1(command));

                    if (command.contains("app.Mode") && command.contains("app.Enabled"))
                    {
                        if (stallPolling)
                            pollWaitingForReply = true;
                        else
                            peer->write(makeReply(sequence, "VBS Single sweep;VBS True"));
                    }
                    else if (command.startsWith("VBS?") && command.contains("app.Mode"))
                        peer->write(makeReply(sequence, "VBS Single sweep"));
                    else if (command.startsWith("VBS?") && command.contains("app.Enabled"))
                        peer->write(makeReply(sequence, "VBS True"));
                    else if (command.startsWith("VBS?") && command.contains("app.Unavailable"))
                        peer->write(makeReply(sequence, "VBS Object doesn't support this property or method"));
                }
            });
        });

        QTemporaryFile config;
        QVERIFY(config.open());
        const QByteArray xml = R"(<LEDevice><Connection IP="127.0.0.1"/>
            <Visa>
            <Connection DataType="String" Flag="r"><ID>Mode</ID><Command>app.Mode</Command></Connection>
            <Connection DataType="Boolean"><ID>Enabled</ID><Command>app.Enabled</Command></Connection>
            <Connection DataType="Double" Optional="true"><ID>Unavailable</ID><Command>app.Unavailable</Command></Connection>
            <Connection DataType="Boolean" Flag="a"><ID>Force</ID><Command>app.Acquisition.ForceTrigger</Command></Connection>
            </Visa></LEDevice>)";
        QCOMPARE(config.write(xml), xml.size());
        config.close();

        Messenger messenger;
        QSignalSpy messages(&messenger, &Messenger::Received);
        std::unique_ptr<Platform_Interface> device(fabric->GetInterface(&messenger));
        device->GetObject()->setObjectName("Scope");
        InterfaceData path;
        path.SetData(config.fileName());
        emit messenger.MessageSender("load", "Scope", path);
        QVERIFY(device->GetSymbol("Scope::Enabled"));
        QVERIFY(!device->GetSymbol("Scope::unknown"));
        QTRY_VERIFY(sawMessage(messages, "set", "Scope::Enabled"));
        QTRY_VERIFY(sawMessage(messages, "set", "Scope::Mode"));
        for (const auto &message : messages)
        {
            if (message[0] == "set" && message[1] == "Scope::Mode")
                QCOMPARE(qvariant_cast<InterfaceData>(message[2]).GetString(), QString("Single sweep"));
            if (message[0] == "set" && message[1] == "Scope::Enabled")
                QVERIFY(qvariant_cast<InterfaceData>(message[2]).GetBool());
        }

        // A second load must not reopen the socket or append duplicate queries.
        emit messenger.MessageSender("load", "Scope", path);
        InterfaceData setting;
        setting.SetData(false);
        setting.SetType("Parameter");
        emit messenger.MessageSender("set", "Scope::Enabled", setting);
        QTRY_VERIFY(commands.contains("VBS 'app.Enabled=0'"));
        setting.SetData(5.0);
        emit messenger.MessageSender("set", "Scope::Unavailable", setting);
        InterfaceData push;
        push.SetData(false);
        emit messenger.MessageSender("set", "Scope::Force", push);
        push.SetData(true);
        emit messenger.MessageSender("set", "Scope::Force", push);
        QTRY_VERIFY(commands.contains("VBS 'app.Acquisition.ForceTrigger'"));
        QCOMPARE(commands.count("VBS 'app.Acquisition.ForceTrigger'"), 1);
        QCOMPARE(commands.count("VBS? 'Return =app.Unavailable'; "), 1);
        QVERIFY(!commands.contains("VBS 'app.Unavailable=5'"));
        QCOMPARE(commands.count("Comm_ForMaT DEF9, WORD, BIN"), 1);
        QVERIFY(!sawMessage(messages, "CloseProject", "Scope"));

        stallPolling = true;
        QTRY_VERIFY(pollWaitingForReply);
        auto *worker = device->GetObject()->findChild<QThread *>();
        device->MessageReceiver("CloseProject", "Scope", {});
        QTRY_VERIFY_WITH_TIMEOUT(!worker->isRunning(), 1000);
        QVERIFY(!sawMessage(messages, "CloseProject", "Scope"));
    }

private:
    QPluginLoader loader;
    Platform_Fabric *fabric = nullptr;
};

QTEST_GUILESS_MAIN(PluginLifecycleTests)
#include "PluginLifecycleTests.moc"
