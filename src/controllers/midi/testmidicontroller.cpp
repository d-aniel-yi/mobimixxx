#include "controllers/midi/testmidicontroller.h"

#include <QDir>

#include "control/controlobject.h"
#include "moc_testmidicontroller.cpp"

TestMidiController::TestMidiController(const QString& name, const QString& folder)
        : MidiController(name),
          m_in(QDir(folder).filePath(QStringLiteral("in"))),
          m_out(QDir(folder).filePath(QStringLiteral("out"))) {
    setInputDevice(true);
    setOutputDevice(true);
}

TestMidiController::~TestMidiController() {
    if (isOpen()) {
        close();
    }
}

int TestMidiController::open(const QString& resourcePath) {
    if (!m_in.open(QIODevice::ReadOnly) || !m_out.open(QIODevice::WriteOnly)) {
        return -1;
    }
    startEngine();
    applyMapping(resourcePath);
    setOpen(true);
    return 0;
}

int TestMidiController::close() {
    stopEngine();
    MidiController::close();
    m_in.close();
    m_out.close();
    setOpen(false);
    return 0;
}

bool TestMidiController::poll() {
    m_pending += m_in.readAll();
    for (int end = m_pending.indexOf('\n'); end >= 0; end = m_pending.indexOf('\n')) {
        const QString line = QString::fromUtf8(m_pending.left(end)).trimmed();
        m_pending.remove(0, end + 1);
        handle(line);
    }
    return true;
}

void TestMidiController::handle(const QString& line) {
    const QStringList words = line.split(QChar(' '), Qt::SkipEmptyParts);
    // Groups may hold a space, as in [Mixer Profile]
    if (line.startsWith(QStringLiteral("get "))) {
        const QString name = line.mid(4).trimmed();
        const ConfigKey key = ConfigKey::parseCommaSeparated(name);
        write(QStringLiteral("%1 %2").arg(name,
                ControlObject::exists(key) ? QString::number(ControlObject::get(key), 'g', 12)
                                           : QStringLiteral("missing")));
    } else if (line.startsWith(QStringLiteral("set ")) && words.size() >= 3) {
        const QString name = line.mid(4, line.lastIndexOf(QChar(' ')) - 4).trimmed();
        ControlObject::set(ConfigKey::parseCommaSeparated(name), words.last().toDouble());
    } else if (words.size() == 3) {
        receivedShortMessage(static_cast<unsigned char>(words.at(0).toUInt(nullptr, 16)),
                static_cast<unsigned char>(words.at(1).toUInt(nullptr, 16)),
                static_cast<unsigned char>(words.at(2).toUInt(nullptr, 16)),
                mixxx::Duration::fromMillis(0));
    }
}

void TestMidiController::sendShortMsg(
        unsigned char status, unsigned char byte1, unsigned char byte2) {
    write(QStringLiteral("%1 %2 %3")
                    .arg(status, 2, 16, QChar('0'))
                    .arg(byte1, 2, 16, QChar('0'))
                    .arg(byte2, 2, 16, QChar('0')));
}

bool TestMidiController::sendBytes(const QByteArray& data) {
    write(QString::fromLatin1(data.toHex(' ')));
    return true;
}

void TestMidiController::write(const QString& line) {
    m_out.write(line.toUtf8() + '\n');
    m_out.flush();
}

TestMidiEnumerator::~TestMidiEnumerator() {
    qDeleteAll(m_devices);
}

QList<Controller*> TestMidiEnumerator::queryDevices() {
    if (m_devices.isEmpty()) {
        const QString name = qEnvironmentVariable(
                "MOBIMIXXX_TEST_MIDI_NAME", QStringLiteral("DDJ-FLX10"));
        m_devices.append(new TestMidiController(name, m_folder));
    }
    return m_devices;
}
