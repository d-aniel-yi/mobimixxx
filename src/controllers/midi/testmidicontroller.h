#pragma once

#include <QFile>

#include "controllers/midi/midicontroller.h"
#include "controllers/midi/midienumerator.h"

/// mobimixxx: a MIDI controller made of two files, to test a mapping in the
/// running app without the hardware. Set MOBIMIXXX_TEST_MIDI to a folder.
///
/// Every line added to `in` there is one of
///   90 35 7f                        a MIDI message, in hex
///   get [Channel1],quantize         writes the value of a control to `out`
///   set [Channel1],quantize 1       sets a control
/// Messages to the controller are written to `out` in hex.
class TestMidiController : public MidiController {
    Q_OBJECT
  public:
    TestMidiController(const QString& name, const QString& folder);
    ~TestMidiController() override;

    PhysicalTransportProtocol getPhysicalTransportProtocol() const override {
        return PhysicalTransportProtocol::UNKNOWN;
    }
    QString getVendorString() const override {
        return {};
    }
    QString getProductString() const override {
        return getName();
    }
    std::optional<uint16_t> getVendorId() const override {
        return std::nullopt;
    }
    std::optional<uint16_t> getProductId() const override {
        return std::nullopt;
    }
    QString getSerialNumber() const override {
        return {};
    }
    std::optional<uint8_t> getUsbInterfaceNumber() const override {
        return std::nullopt;
    }

  private slots:
    bool poll() override;

  protected:
    void sendShortMsg(unsigned char status,
            unsigned char byte1,
            unsigned char byte2) override;

  private:
    int open(const QString& resourcePath) override;
    int close() override;
    bool sendBytes(const QByteArray& data) override;
    bool isPolling() const override {
        return true;
    }
    void handle(const QString& line);
    void write(const QString& line);

    QFile m_in;
    QFile m_out;
    QByteArray m_pending;
};

class TestMidiEnumerator : public MidiEnumerator {
    Q_OBJECT
  public:
    explicit TestMidiEnumerator(const QString& folder)
            : m_folder(folder) {
    }
    ~TestMidiEnumerator() override;
    QList<Controller*> queryDevices() override;

  private:
    const QString m_folder;
    QList<Controller*> m_devices;
};
