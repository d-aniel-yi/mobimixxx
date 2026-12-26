#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>

class QNetworkReply;
class QWidget;

/// mobimixxx: looks for a newer version among the releases on GitHub when
/// asked to, and starts the script that installs it. Never looks by itself.
class PlayerUpdater : public QObject {
    Q_OBJECT
  public:
    PlayerUpdater(const QString& resourcePath, QWidget* pParent);

    /// Looks for a newer version and shows the result
    void check();

    QString version() const {
        return m_version;
    }

    struct Release {
        QString version;
        QString notes;
        QString page; // the release on GitHub, for macOS and Linux
        qint64 bytes{0};

        bool isValid() const {
            return !version.isEmpty();
        }
    };
    /// Reads the answer of GitHub. Invalid without a download for Windows.
    static Release parseRelease(const QByteArray& json);
    static bool isNewer(const QString& version, const QString& than);

  signals:
    /// The app has to close, so that its files can be replaced
    void installing();

  private:
    void showAnswer(QNetworkReply* pReply);
    void install();
    /// Returns true if the first button was chosen
    bool ask(const QString& title,
            const QString& text,
            const QString& yes,
            const QString& no = QString());

    const QString m_scriptPath;
    QWidget* const m_pParent;
    QString m_version;
    QString m_page;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_pReply;
};
