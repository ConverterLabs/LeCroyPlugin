#pragma once

#include <QByteArrayView>
#include <optional>
#include <vector>

struct ScopeWaveform
{
    std::vector<double> time;
    std::vector<double> value;
};

// Decodes the primary array of a single-sweep IEEE 488.2 binary WAVEFORM? reply.
std::optional<ScopeWaveform> DecodeWaveform(QByteArrayView reply);
