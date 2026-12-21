#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <functional>

#include "preferences/usersettings.h"

class QWidget;

/// mobimixxx: everything that writes to a rekordbox stick goes through here.
///
/// - Each kind of change can be turned off on UTILITY ([mobimixxx],write_*).
/// - With [mobimixxx],write_ask on, a panel asks before every save.
/// - Each file is copied to PIONEER/mobimixxx/backup/<session> on the stick
///   before its first change in a session.
/// - A file is never changed in place: the new one is written next to it and
///   then takes its place, so a stick pulled meanwhile keeps the old or the new
///   file, never half of one.
class StickWriter : public QObject {
    Q_OBJECT
  public:
    enum class Item {
        Cues,
        History,
        MySettings,
        Rating,
        TagList,
    };

    StickWriter(UserSettingsPointer pConfig, QObject* pParent);

    /// Where the panels are shown, styled as it is
    void setSkinWidget(QWidget* pSkinWidget);

    bool enabled(Item item) const;

    /// Asks if set to, then calls `write`, which returns an error or nothing.
    /// `what` names the change for the panel, `stickPath` the stick it is on.
    void request(Item item,
            const QString& stickPath,
            const QString& what,
            std::function<QString(StickWriter*)> write);

    /// Whether nothing waits to be asked or saved
    bool isIdle() const {
        return !m_asking && m_pending.isEmpty();
    }

    /// For `write`: backs up, then replaces or creates `filePath` on `stickPath`.
    /// Returns an error or nothing.
    /// A short notice at the bottom of the screen
    void notify(const QString& text, bool error);

    QString replaceFile(const QString& stickPath,
            const QString& filePath,
            const QByteArray& content);

  signals:
    /// Everything asked has been answered and saved
    void idle();

  private:
    struct Request {
        Item item;
        QString stickPath;
        QString what;
        std::function<QString(StickWriter*)> write;
    };

    void showNext();
    void run(const Request& request);
    QString backup(const QString& stickPath, const QString& filePath);

    const UserSettingsPointer m_pConfig;
    QPointer<QWidget> m_pSkinWidget;
    QList<Request> m_pending;
    bool m_asking{false};
    // Session folder on each stick, and the files already copied there
    QString m_session;
    QSet<QString> m_backedUp;
    QSet<QString> m_warnedOneLibrary;
};
