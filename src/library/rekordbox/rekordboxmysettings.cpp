#include "library/rekordbox/rekordboxmysettings.h"

#include <QDir>
#include <QFile>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>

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

QString folderOf(const QString& devicePath) {
    // Where rekordbox put the library, to keep everything together
    for (const auto& folder : {QStringLiteral("PIONEER"), QStringLiteral(".PIONEER")}) {
        if (QDir(devicePath).exists(folder + QStringLiteral("/rekordbox"))) {
            return folder;
        }
    }
    return QStringLiteral("PIONEER");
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

// What rekordbox 6 writes for its defaults
const QByteArray kDefault1 = QByteArray::fromHex(
        "78563412020000008183818881018281810101018280808180818000008100008181818081800000");
const QByteArray kDefault2 = QByteArray::fromHex(
        "81808383810000000000808185000000000000000000000000000000000000000000000000000000");

QByteArray file(const QByteArray& data) {
    QByteArray content;
    const auto addNumber = [&content](quint32 value) {
        char bytes[4];
        qToLittleEndian(value, bytes);
        content.append(bytes, 4);
    };
    const auto addText = [&content](const char* text) {
        QByteArray padded(text);
        padded.resize(32, '\0');
        content.append(padded);
    };
    addNumber(0x60);
    addText("PIONEER");
    addText("rekordbox");
    addText("0.001");
    addNumber(kDataLength);
    content.append(data);
    addNumber(checksum(data));
    return content;
}

void put(QByteArray* pData, int position, int choice) {
    (*pData)[position] = static_cast<char>(kFirstChoice + choice);
}

} // namespace

QList<std::pair<QString, QByteArray>> mySettingsFiles(
        const QString& devicePath, const MySettings& settings) {
    QByteArray data = readData(devicePath, QStringLiteral("MYSETTING.DAT"));
    if (data.isEmpty()) {
        data = kDefault1;
    }
    QByteArray data2 = readData(devicePath, QStringLiteral("MYSETTING2.DAT"));
    if (data2.isEmpty()) {
        data2 = kDefault2;
    }
    const auto onOffTo = [](QByteArray* pData, int position, const std::optional<bool>& value) {
        if (value) {
            put(pData, position, *value ? 1 : 0);
        }
    };
    onOffTo(&data, kQuantize, settings.quantize);
    if (settings.quantizeBeat) {
        put(&data, kQuantizeBeat, 3 - std::clamp(*settings.quantizeBeat, 0, 3));
    }
    onOffTo(&data, kSync, settings.sync);
    onOffTo(&data, kAutoCue, settings.autoCue);
    // Hot Cue is not one of the levels on the stick, so it stays as it was
    if (settings.autoCueLevel && *settings.autoCueLevel != 1) {
        put(&data, kAutoCueLevel, *settings.autoCueLevel == 0 ? 8 : 9 - *settings.autoCueLevel);
    }
    onOffTo(&data, kTimeMode, settings.timeRemain);
    onOffTo(&data, kJogMode, settings.vinylMode);
    onOffTo(&data, kMasterTempo, settings.masterTempo);
    if (settings.tempoRange) {
        constexpr std::array<double, 4> kRanges = {0.06, 0.10, 0.16, 1.0};
        const auto pClosest = std::min_element(kRanges.begin(), kRanges.end(),
                [&](double a, double b) {
                    return std::abs(a - *settings.tempoRange) < std::abs(b - *settings.tempoRange);
                });
        put(&data, kTempoRange, static_cast<int>(std::distance(kRanges.begin(), pClosest)));
    }
    if (settings.beatJumpBeats) {
        constexpr std::array<double, 8> kBeats = {0.5, 1, 2, 4, 8, 16, 32, 64};
        const auto pFound = std::find(kBeats.begin(), kBeats.end(), *settings.beatJumpBeats);
        if (pFound != kBeats.end()) {
            put(&data2, kBeatJump, static_cast<int>(pFound - kBeats.begin()));
        }
    }
    const QDir folder(QDir(devicePath).filePath(folderOf(devicePath)));
    return {{folder.filePath(QStringLiteral("MYSETTING.DAT")), file(data)},
            {folder.filePath(QStringLiteral("MYSETTING2.DAT")), file(data2)}};
}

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
