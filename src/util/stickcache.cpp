#include "util/stickcache.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>

#include "util/logger.h"

namespace mixxx {

namespace {

const Logger kLogger("StickCache");

// Bigger files are read from the stick, as copying them would hold up
// loading too long
constexpr qint64 kMaxCopyBytes = 120 * 1024 * 1024;

QMutex s_mutex;
QStringList s_sticks;
// The copy each deck reads, by group
QHash<QString, QPair<QString, QString>> s_copies; // group -> (location, copy)

QString cacheFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
            QStringLiteral("/deck-copies");
}

/// [Channel1] -> Channel1
QString folderName(const QString& group) {
    QString name = group;
    name.remove(QLatin1Char('[')).remove(QLatin1Char(']'));
    return name;
}

bool isDeck(const QString& group) {
    return group.startsWith(QStringLiteral("[Channel"));
}

bool onStick(const QString& location) {
    QMutexLocker locker(&s_mutex);
    for (const auto& stick : std::as_const(s_sticks)) {
        if (location.startsWith(stick + QLatin1Char('/'))) {
            return true;
        }
    }
    return false;
}

} // namespace

// static
void StickCache::setSticks(const QStringList& roots) {
    QMutexLocker locker(&s_mutex);
    s_sticks = roots;
}

// static
QString StickCache::readFrom(const QString& group, const QString& location) {
    if (!isDeck(group)) {
        return location;
    }
    const QDir folder(cacheFolder() + QLatin1Char('/') + folderName(group));
    // The track this deck had before goes
    if (folder.exists()) {
        const auto old = folder.entryInfoList(QDir::Files);
        for (const auto& file : old) {
            QFile::remove(file.absoluteFilePath());
        }
    }
    {
        QMutexLocker locker(&s_mutex);
        s_copies.remove(group);
    }
    const QFileInfo source(location);
    if (!onStick(location) || source.size() > kMaxCopyBytes || !QDir().mkpath(folder.path())) {
        return location;
    }
    const QString copy = folder.filePath(source.fileName());
    const QString partial = copy + QStringLiteral(".part");
    QFile::remove(partial);
    if (!QFile::copy(location, partial) || !QFile::rename(partial, copy)) {
        QFile::remove(partial);
        kLogger.warning() << "Could not copy" << location << "for" << group;
        return location;
    }
    QMutexLocker locker(&s_mutex);
    s_copies.insert(group, {location, copy});
    return copy;
}

// static
bool StickCache::hasCopy(const QString& group, const QString& location) {
    QMutexLocker locker(&s_mutex);
    const auto it = s_copies.constFind(group);
    return it != s_copies.constEnd() && it->first == location;
}

// static
void StickCache::clear() {
    QDir(cacheFolder()).removeRecursively();
    QMutexLocker locker(&s_mutex);
    s_copies.clear();
}

} // namespace mixxx
