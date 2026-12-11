#include "WaveformDecoder.h"

#include <QtEndian>
#include <cmath>
#include <cstring>

namespace
{
template<typename Number, typename Bits>
Number floatingValue(Bits bits)
{
    static_assert(sizeof(Number) == sizeof(Bits));
    Number result;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

QByteArrayView binaryBlock(QByteArrayView reply)
{
    const qsizetype marker = reply.indexOf('#');
    if (marker < 0 || reply.size() - marker < 2)
        return {};

    const int digits = reply[marker + 1] - '0';
    const qsizetype start = marker + 2;
    if (digits < 1 || digits > 9 || digits > reply.size() - start)
        return {};

    qsizetype length = 0;
    for (const char digit : reply.sliced(start, digits))
    {
        if (digit < '0' || digit > '9')
            return {};
        length = length * 10 + (digit - '0');
    }

    const qsizetype offset = start + digits;
    return length <= reply.size() - offset ? reply.sliced(offset, length) : QByteArrayView{};
}
}

std::optional<ScopeWaveform> DecodeWaveform(QByteArrayView reply)
{
    // Field offsets and data-array order are defined by LeCroy's WAVEDESC1 template.
    constexpr qsizetype RequiredDescriptorBytes = 188;
    const QByteArrayView block = binaryBlock(reply);
    if (block.size() < RequiredDescriptorBytes || !block.startsWith("WAVEDESC"))
        return std::nullopt;

    const char *desc = block.data();
    const auto order = qFromLittleEndian<quint16>(desc + 34);
    if (order > 1)
        return std::nullopt;
    const auto field = [desc, order](auto type, qsizetype offset) {
        using T = decltype(type);
        return order == 1 ? qFromLittleEndian<T>(desc + offset) : qFromBigEndian<T>(desc + offset);
    };

    const auto format = field(qint16{}, 32);
    if ((format != 0 && format != 1) || field(qint32{}, 144) > 1)
        return std::nullopt;
    const int sampleWidth = format + 1;
    const auto descriptorLength = field(qint32{}, 36);
    if (descriptorLength < RequiredDescriptorBytes || descriptorLength > block.size())
        return std::nullopt;

    // RIS_SWEEPS follows the basic descriptor fields in the documented format.
    if (descriptorLength >= 324 && field(qint16{}, 322) > 1)
        return std::nullopt;

    qint64 sampleOffset = descriptorLength;
    for (const int offset : {40, 44, 48, 52, 56})
    {
        const auto length = field(qint32{}, offset);
        if (length < 0)
            return std::nullopt;
        sampleOffset += length;
    }

    const auto sampleBytes = field(qint32{}, 60);
    const auto pointCount = field(qint32{}, 116);
    const auto firstPoint = field(qint32{}, 124);
    const auto lastPoint = field(qint32{}, 128);
    if (sampleOffset > block.size() || sampleBytes <= 0 ||
        sampleBytes > block.size() - sampleOffset || sampleBytes % sampleWidth != 0 ||
        pointCount > sampleBytes / sampleWidth || firstPoint < 0 ||
        lastPoint < firstPoint || lastPoint >= pointCount)
        return std::nullopt;

    const double gain = floatingValue<float>(field(quint32{}, 156));
    const double verticalOffset = floatingValue<float>(field(quint32{}, 160));
    const double interval = floatingValue<float>(field(quint32{}, 176));
    const double timeOffset = floatingValue<double>(field(quint64{}, 180));
    if (!std::isfinite(gain) || !std::isfinite(verticalOffset) ||
        !std::isfinite(interval) || !std::isfinite(timeOffset) || interval <= 0)
        return std::nullopt;

    ScopeWaveform waveform;
    const auto validCount = static_cast<std::size_t>(lastPoint - firstPoint + 1);
    waveform.time.reserve(validCount);
    waveform.value.reserve(validCount);
    for (qint32 point = firstPoint; point <= lastPoint; ++point)
    {
        const auto byteOffset = sampleOffset + qint64(point) * sampleWidth;
        const auto sample = format == 0 ? static_cast<qint8>(desc[byteOffset])
                                        : field(qint16{}, byteOffset);
        waveform.time.push_back(timeOffset + interval * point);
        waveform.value.push_back(gain * sample - verticalOffset);
    }
    return waveform;
}
