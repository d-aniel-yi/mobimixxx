// mobimixxx: checks SQLCipher and its crypto on the machine it runs on (in CI,
// the Windows BCrypt provider): opens a database encrypted elsewhere with the
// OneLibrary key, changes a rating, and reads the change back.
//
//   mobimixxx-onelibrary-check tools/mobimixxx/fixtures/onelibrary-test.db

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

#include "library/rekordbox/onelibrary.h"

using mixxx::rekordbox::OneLibrary;

namespace {

int fail(const char* what, const QString& detail = QString()) {
    std::printf("FAIL %s %s\n", what, qPrintable(detail));
    return 1;
}

int rating(const QString& path, int contentId) {
    OneLibrary library(path);
    const auto rows = library.select(
            QStringLiteral("SELECT rating FROM content WHERE content_id = ?"), {contentId});
    return rows.isEmpty() ? -1 : rows.first().value(0).toInt();
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 2) {
        return fail("usage: mobimixxx-onelibrary-check <database>");
    }
    const QString fixture = QString::fromLocal8Bit(argv[1]);
    {
        OneLibrary library(fixture);
        if (!library.isOpen()) {
            return fail("open", library.error());
        }
        const auto rows = library.select(QStringLiteral("SELECT count(*), sum(rating) FROM content"));
        if (rows.isEmpty() || rows.first().value(0).toInt() != 2 ||
                rows.first().value(1).toInt() != 7) {
            return fail("read", library.error());
        }
    }
    QFile file(fixture);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail("copy");
    }
    QByteArray database = file.readAll();
    const QByteArray original = database;
    if (const QString error = mixxx::rekordbox::setOneLibraryRating(&database, 2, 1);
            !error.isEmpty()) {
        return fail("write", error);
    }
    if (database == original) {
        return fail("write", QStringLiteral("nothing changed"));
    }
    QTemporaryDir folder;
    const QString changed = folder.filePath(QStringLiteral("changed.db"));
    QFile out(changed);
    if (!out.open(QIODevice::WriteOnly) || out.write(database) != database.size()) {
        return fail("save");
    }
    out.close();
    if (rating(changed, 2) != 1 || rating(changed, 1) != 3) {
        return fail("read back");
    }
    std::printf("OK: SQLCipher opens, changes and reads back the OneLibrary test database\n");
    return 0;
}
