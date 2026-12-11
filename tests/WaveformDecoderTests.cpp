#include "../Osci/WaveformDecoder.h"

#include <QTest>
#include <QtEndian>
#include <cstring>

namespace
{
constexpr qsizetype DescriptorSize = 346;
constexpr qsizetype PrefixSize = 20;

template<typename T>
void writeField(QByteArray &block, qsizetype offset, T value, bool littleEndian)
{
    if (littleEndian)
        qToLittleEndian(value, block.data() + offset);
    else
        qToBigEndian(value, block.data() + offset);
}

QByteArray makeReply(bool littleEndian, bool word)
{
    constexpr int UserTextSize = 5;
    constexpr int TriggerTableSize = 16;
    constexpr int Points = 4;
    const int width = word ? 2 : 1;
    const int dataOffset = DescriptorSize + UserTextSize + TriggerTableSize;
    QByteArray block(dataOffset + Points * width, '\0');
    std::memcpy(block.data(), "WAVEDESC", 8);
    writeField<quint16>(block, 32, word, littleEndian);
    writeField<quint16>(block, 34, littleEndian, littleEndian);
    writeField<qint32>(block, 36, DescriptorSize, littleEndian);
    writeField<qint32>(block, 40, UserTextSize, littleEndian);
    writeField<qint32>(block, 48, TriggerTableSize, littleEndian);
    writeField<qint32>(block, 60, Points * width, littleEndian);
    writeField<qint32>(block, 116, Points, littleEndian);
    writeField<qint32>(block, 124, 1, littleEndian);
    writeField<qint32>(block, 128, 3, littleEndian);
    writeField<quint32>(block, 156, 0x3f000000, littleEndian); // gain = 0.5
    writeField<quint32>(block, 160, 0x3f800000, littleEndian); // offset = 1
    writeField<quint32>(block, 176, 0x3e800000, littleEndian); // interval = 0.25
    writeField<quint64>(block, 180, 0xbff0000000000000ULL, littleEndian); // t0 = -1

    if (word)
    {
        writeField<qint16>(block, dataOffset + 2, -2, littleEndian);
        writeField<qint16>(block, dataOffset + 4, 8, littleEndian);
        writeField<qint16>(block, dataOffset + 6, 300, littleEndian);
    }
    else
    {
        block[dataOffset + 1] = static_cast<char>(-2);
        block[dataOffset + 2] = 8;
        block[dataOffset + 3] = 30;
    }
    return "C1:WF ALL#9" + QByteArray::number(block.size()).rightJustified(9, '0') + block + '\n';
}
}

class WaveformDecoderTests : public QObject
{
    Q_OBJECT

private slots:
    void decodesValidRangeAndScaling_data()
    {
        QTest::addColumn<bool>("littleEndian");
        QTest::addColumn<bool>("word");
        QTest::newRow("little-endian-word") << true << true;
        QTest::newRow("big-endian-word") << false << true;
        QTest::newRow("byte") << true << false;
    }

    void decodesValidRangeAndScaling()
    {
        QFETCH(bool, littleEndian);
        QFETCH(bool, word);
        const auto wave = DecodeWaveform(makeReply(littleEndian, word));
        QVERIFY(wave.has_value());
        QCOMPARE(wave->time, (std::vector<double>{-0.75, -0.5, -0.25}));
        QCOMPARE(wave->value, (std::vector<double>{-2.0, 3.0, word ? 149.0 : 14.0}));
    }

    void rejectsMalformedWaveforms_data()
    {
        QTest::addColumn<QByteArray>("reply");
        const auto valid = makeReply(true, true);
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("truncated-descriptor") << valid.left(PrefixSize + 187);
        QTest::newRow("truncated-sample-array") << valid.chopped(2);
        auto invalid = valid;
        invalid[PrefixSize - 1] = '-';
        QTest::newRow("bad-block-length") << invalid;
        invalid = valid;
        writeField<qint32>(invalid, PrefixSize + 40, -1, true);
        QTest::newRow("negative-section-size") << invalid;
        invalid = valid;
        writeField<qint32>(invalid, PrefixSize + 60, 9, true);
        QTest::newRow("odd-word-array-size") << invalid;
        invalid = valid;
        writeField<qint32>(invalid, PrefixSize + 128, 4, true);
        QTest::newRow("last-valid-outside-array") << invalid;
        invalid = valid;
        writeField<qint32>(invalid, PrefixSize + 144, 2, true);
        QTest::newRow("unsupported-multi-segment") << invalid;
    }

    void rejectsMalformedWaveforms()
    {
        QFETCH(QByteArray, reply);
        QVERIFY(!DecodeWaveform(reply).has_value());
    }
};

QTEST_APPLESS_MAIN(WaveformDecoderTests)
#include "WaveformDecoderTests.moc"
