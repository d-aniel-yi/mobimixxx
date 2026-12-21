#include "util/ejectdrive.h"

#include <QCoreApplication>
#include <QDir>
#include <QObject>
#include <QProcess>
#include <QStorageInfo>
#include <QThread>

#ifdef Q_OS_WIN
#include <windows.h>
#include <winioctl.h>
#endif

namespace mixxx {

namespace {

#ifdef Q_OS_WIN
/// The steps Microsoft describes for ejecting removable media: lock the
/// volume, take it down, allow removal, eject.
QString ejectWindowsVolume(const QString& mountPath) {
    const QString root = QDir::toNativeSeparators(QDir(mountPath).absolutePath());
    if (root.size() < 2 || root.at(1) != QLatin1Char(':')) {
        return QObject::tr("%1 is not a drive").arg(root);
    }
    const QString volume = QStringLiteral("\\\\.\\%1:").arg(root.at(0));
    HANDLE hVolume = CreateFileW(reinterpret_cast<LPCWSTR>(volume.utf16()),
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);
    if (hVolume == INVALID_HANDLE_VALUE) {
        return QObject::tr("the drive could not be opened");
    }
    DWORD bytes = 0;
    FlushFileBuffers(hVolume);
    // Something may still have a file open for a moment
    bool locked = false;
    constexpr int kTries = 20;
    for (int i = 0; i < kTries && !locked; ++i) {
        locked = DeviceIoControl(hVolume, FSCTL_LOCK_VOLUME, nullptr, 0, nullptr, 0, &bytes, nullptr) !=
                FALSE;
        if (!locked) {
            QThread::msleep(250);
        }
    }
    if (!locked) {
        CloseHandle(hVolume);
        return QObject::tr("a program still uses the stick");
    }
    if (DeviceIoControl(hVolume, FSCTL_DISMOUNT_VOLUME, nullptr, 0, nullptr, 0, &bytes, nullptr) ==
            FALSE) {
        CloseHandle(hVolume);
        return QObject::tr("the drive could not be taken out of use");
    }
    PREVENT_MEDIA_REMOVAL allow{};
    allow.PreventMediaRemoval = FALSE;
    DeviceIoControl(hVolume,
            IOCTL_STORAGE_MEDIA_REMOVAL,
            &allow,
            sizeof(allow),
            nullptr,
            0,
            &bytes,
            nullptr);
    // Not every stick takes this; taken out of use, it is safe to pull anyway
    DeviceIoControl(hVolume, IOCTL_STORAGE_EJECT_MEDIA, nullptr, 0, nullptr, 0, &bytes, nullptr);
    CloseHandle(hVolume);
    return {};
}
#endif

#ifndef Q_OS_WIN
QString run(const QString& program, const QStringList& arguments) {
    QProcess process;
    process.start(program, arguments);
    constexpr int kWaitMillis = 15000;
    if (!process.waitForFinished(kWaitMillis) || process.exitStatus() != QProcess::NormalExit ||
            process.exitCode() != 0) {
        const QString error = QString::fromUtf8(process.readAllStandardError()).trimmed();
        return error.isEmpty() ? QObject::tr("%1 did not finish").arg(program) : error;
    }
    return {};
}
#endif

} // namespace

QString ejectDrive(const QString& mountPath) {
    // Never the drive of the system or of this app
    const QString root = QStorageInfo(mountPath).rootPath();
    if (root.isEmpty() || root == QStorageInfo::root().rootPath() ||
            root == QStorageInfo(QCoreApplication::applicationDirPath()).rootPath()) {
        if (!qEnvironmentVariableIsSet("MOBIMIXXX_TEST_EJECT")) {
            return QObject::tr("this drive is not a USB stick");
        }
    }
    if (qEnvironmentVariableIsSet("MOBIMIXXX_TEST_EJECT")) {
        QDir parent(mountPath);
        const QString name = parent.dirName();
        parent.cdUp();
        return parent.rename(name, QStringLiteral(".") + name + QStringLiteral(".ejected"))
                ? QString()
                : QObject::tr("the test stick could not be moved");
    }
#if defined(Q_OS_WIN)
    return ejectWindowsVolume(mountPath);
#elif defined(Q_OS_MACOS)
    return run(QStringLiteral("diskutil"), {QStringLiteral("eject"), mountPath});
#else
    const QString device = QString::fromLocal8Bit(QStorageInfo(mountPath).device());
    if (device.isEmpty()) {
        return QObject::tr("the drive was not found");
    }
    if (const QString error = run(QStringLiteral("udisksctl"),
                {QStringLiteral("unmount"), QStringLiteral("-b"), device});
            !error.isEmpty()) {
        return error;
    }
    // Switching it off is a nicety; unmounted, it is safe to pull
    run(QStringLiteral("udisksctl"), {QStringLiteral("power-off"), QStringLiteral("-b"), device});
    return {};
#endif
}

} // namespace mixxx
