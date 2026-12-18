#include "library/rekordbox/rekordboxstems.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <algorithm>

namespace mixxx {
namespace rekordbox {

namespace {

const QStringList kStemEndings = {
        QStringLiteral(".stem.mp4"),
        QStringLiteral(".stem.m4a"),
};

struct StemIndex {
    QDateTime modified;
    QHash<QString, QString> files;
};

StemIndex buildIndex(const QDir& directory, const QDateTime& modified) {
    StemIndex index;
    index.modified = modified;
    QDirIterator it(directory.path(),
            QDir::Files | QDir::Readable,
            QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QString name = it.fileName().toLower();
        for (const auto& ending : kStemEndings) {
            if (name.endsWith(ending)) {
                index.files.insert(name.chopped(ending.length()), path);
            }
        }
    }
    return index;
}

} // anonymous namespace

QString findStemFile(const QString& devicePath, const QString& location) {
    if (devicePath.isEmpty() || location.isEmpty()) {
        return {};
    }
    const QDir directory(QDir(devicePath).filePath(kStemDirectory));
    const QFileInfo info(directory.path());
    if (!info.isDir()) {
        return {};
    }
    // Only used from the GUI thread, where tracks are loaded. Read again when
    // the folder changes, or after a minute for changes in its subfolders.
    static QHash<QString, StemIndex> s_indexes;
    static QDateTime s_checked;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    auto it = s_indexes.find(devicePath);
    if (it == s_indexes.end() || it->modified != info.lastModified() ||
            s_checked.secsTo(now) > 60) {
        it = s_indexes.insert(devicePath, buildIndex(directory, info.lastModified()));
        s_checked = now;
    }
    return it->files.value(QFileInfo(location).completeBaseName().toLower());
}

} // namespace rekordbox
} // namespace mixxx
