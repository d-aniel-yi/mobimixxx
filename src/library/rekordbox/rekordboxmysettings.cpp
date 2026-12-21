#include "library/rekordbox/rekordboxmysettings.h"

#include <QDir>
#include <QFile>
#include <QtEndian>
#include <array>

namespace mixxx {
namespace rekordbox {

namespace {

// Length of the strings, three strings of 32 bytes, length of the data
constexpr int kDataStart = 104;
constexpr int kDataLength = 40;

// Positions in the data of MYSETTING.DAT
constexpr int kQuantize = 10;
constexpr int kSync = 22;
constexpr int kAutoCueLevel = 11;
constexpr int kQuantizeBeat = 24;
constexpr int kAutoCue = 34;
constexpr int kTimeMode = 32;
constexpr int kJogMode = 33;
constexpr int kMasterTempo = 35;
constexpr int kTempoRange = 36;
// Position in the data of MYSETTING2.DAT
constexpr int kBeatJump = 12;

// Every setting is stored as 0x80 plus the number of the choice
constexpr int kFirstChoice = 0x80;

quint16 checksum(const QByteArray& data) {
    // CRC-16/XMODEM
    quint16 crc = 0;
    for (const char byte : data) {
        crc ^= static_cast<quint16>(static_cast<quint8>(byte) << 8);
        for (int bit = 0; bit < 8; ++bit) {
            crc = static_cast<quint16>((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
        }
    }
    return crc;
}

QByteArray readData(const QString& devicePath, const QString& fileName) {
    for (const auto& folder : {QStringLiteral("PIONEER"), QStringLiteral(".PIONEER")}) {
        QFile file(QDir(devicePath).filePath(folder + QChar('/') + fileName));
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray content = file.read(kDataStart + kDataLength + 4);
        if (content.size() < kDataStart + kDataLength + 2 ||
                qFromLittleEndian<quint32>(content.constData() + kDataStart - 4) != kDataLength) {
            continue;
        }
        const QByteArray data = content.mid(kDataStart, kDataLength);
        if (checksum(data) ==
                qFromLittleEndian<quint16>(content.constData() + kDataStart + kDataLength)) {
            return data;
        }
    }
    return {};
}

std::optional<int> choice(const QByteArray& data, int position, int choices) {
    const int value = static_cast<quint8>(data.at(position)) - kFirstChoice;
    if (value < 0 || value >= choices) {
        return std::nullopt;
    }
    return value;
}

std::optional<bool> onOff(const QByteArray& data, int position) {
    const auto value = choice(data, position, 2);
    return value ? std::optional<bool>(*value == 1) : std::nullopt;
}

} // namespace

std::optional<MySettings> readMySettings(const QString& devicePath) {
    MySettings settings;
    const QByteArray data = readData(devicePath, QStringLiteral("MYSETTING.DAT"));
    const QByteArray data2 = readData(devicePath, QStringLiteral("MYSETTING2.DAT"));
    if (data.isEmpty() && data2.isEmpty()) {
        return std::nullopt;
    }
    if (!data.isEmpty()) {
        settings.quantize = onOff(data, kQuantize);
        if (const auto part = choice(data, kQuantizeBeat, 4)) {
            settings.quantizeBeat = 3 - *part; // stored from 1 beat to 1/8
        }
        settings.sync = onOff(data, kSync);
        settings.autoCue = onOff(data, kAutoCue);
        // -36 dB first, Memory Cue last
        if (const auto level = choice(data, kAutoCueLevel, 9)) {
            settings.autoCueLevel = *level == 8 ? 0 : 9 - *level;
        }
        settings.timeRemain = onOff(data, kTimeMode);
        settings.vinylMode = onOff(data, kJogMode);
        settings.masterTempo = onOff(data, kMasterTempo);
        constexpr std::array<double, 4> kRanges = {0.06, 0.10, 0.16, 1.0};
        if (const auto range = choice(data, kTempoRange, kRanges.size())) {
            settings.tempoRange = kRanges[*range];
        }
    }
    if (!data2.isEmpty()) {
        constexpr std::array<double, 8> kBeats = {0.5, 1, 2, 4, 8, 16, 32, 64};
        if (const auto beats = choice(data2, kBeatJump, kBeats.size())) {
            settings.beatJumpBeats = kBeats[*beats];
        }
    }
    return settings;
}

} // namespace rekordbox
} // namespace mixxx
