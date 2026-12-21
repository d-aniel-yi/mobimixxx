#include "library/rekordbox/stickwriter.h"

#include "control/controlobject.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

#include "moc_stickwriter.cpp"

namespace {

const QString kGroup = QStringLiteral("[mobimixxx]");
const QString kBackupFolder = QStringLiteral("PIONEER/mobimixxx/backup");
// Older sessions are removed from the stick
constexpr int kKeptSessions = 5;
constexpr int kNoticeMillis = 2000;

const char* itemKey(StickWriter::Item item) {
    switch (item) {
    case StickWriter::Item::Cues:
        return "write_cues";
    case StickWriter::Item::History:
        return "write_history";
    case StickWriter::Item::MySettings:
        return "write_mysettings";
    case StickWriter::Item::Rating:
        return "write_rating";
    case StickWriter::Item::TagList:
        return "write_taglist";
    }
    return "write_cues";
}

/// The question, with SAVE and DON'T SAVE
class SavePanel : public QFrame {
  public:
    SavePanel(QWidget* pSkinWidget,
            const QString& what,
            std::function<void(bool)> answered)
            : QFrame(pSkinWidget, Qt::Popup),
              m_answered(std::move(answered)) {
        setAttribute(Qt::WA_DeleteOnClose);
        setObjectName(QStringLiteral("SavePanel"));
        auto* pLayout = new QVBoxLayout(this);
        pLayout->setContentsMargins(24, 18, 24, 18);
        pLayout->setSpacing(14);
        auto* pTitle = new QLabel(QObject::tr("SAVE TO USB?"), this);
        pTitle->setObjectName(QStringLiteral("SavePanelTitle"));
        pLayout->addWidget(pTitle);
        auto* pText = new QLabel(what, this);
        pText->setObjectName(QStringLiteral("SavePanelText"));
        pText->setWordWrap(true);
        pLayout->addWidget(pText);
        auto* pButtons = new QHBoxLayout();
        pButtons->setSpacing(10);
        for (const bool save : {false, true}) {
            auto* pButton = new QPushButton(
                    save ? QObject::tr("SAVE") : QObject::tr("DON'T SAVE"), this);
            pButton->setObjectName(save ? QStringLiteral("SavePanelYes")
                                        : QStringLiteral("SavePanelNo"));
            pButton->setFixedSize(180, 56);
            pButton->setFocusPolicy(Qt::NoFocus);
            connect(pButton, &QPushButton::clicked, this, [this, save] { answer(save); });
            pButtons->addWidget(pButton);
        }
        pLayout->addLayout(pButtons);
        setFixedWidth(440);
        adjustSize();
        QWidget* const pWindow = pSkinWidget->window();
        move(pWindow->mapToGlobal(QPoint((pWindow->width() - width()) / 2,
                (pWindow->height() - height()) / 2)));
    }

  protected:
    void closeEvent(QCloseEvent* pEvent) override {
        // Touching beside it is no
        answer(false);
        QFrame::closeEvent(pEvent);
    }

  private:
    void answer(bool save) {
        if (m_answered) {
            const auto answered = std::move(m_answered);
            m_answered = nullptr;
            close();
            answered(save);
        }
    }

    std::function<void(bool)> m_answered;
};

} // namespace

StickWriter::StickWriter(UserSettingsPointer pConfig, QObject* pParent)
        : QObject(pParent),
          m_pConfig(std::move(pConfig)),
          m_session(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HHmmss"))) {
}

void StickWriter::setSkinWidget(QWidget* pSkinWidget) {
    m_pSkinWidget = pSkinWidget;
}

namespace {

/// A switch on UTILITY. Its control, as the configuration file only learns of
/// a change when the app closes.
bool switchedOn(const QString& item) {
    const ConfigKey key(kGroup, item);
    return !ControlObject::exists(key) || ControlObject::get(key) > 0;
}

} // namespace

bool StickWriter::enabled(Item item) const {
    return switchedOn(QString::fromLatin1(itemKey(item)));
}

void StickWriter::request(Item item,
        const QString& stickPath,
        const QString& what,
        std::function<QString(StickWriter*)> write) {
    if (!enabled(item) || stickPath.isEmpty()) {
        return;
    }
    m_pending.append({item, stickPath, what, std::move(write)});
    showNext();
}

void StickWriter::showNext() {
    if (m_asking) {
        return;
    }
    if (m_pending.isEmpty()) {
        emit idle();
        return;
    }
    const Request request = m_pending.takeFirst();
    const bool ask = switchedOn(QStringLiteral("write_ask"));
    if (!ask || !m_pSkinWidget) {
        run(request);
        showNext();
        return;
    }
    m_asking = true;
    QString what = request.what;
    // Once a session for each stick: newer players read OneLibrary, which
    // cannot be written here
    if (!m_warnedOneLibrary.contains(request.stickPath) &&
            QFileInfo::exists(request.stickPath +
                    QStringLiteral("/PIONEER/rekordbox/exportLibrary.db"))) {
        m_warnedOneLibrary.insert(request.stickPath);
        what += QStringLiteral("\n\n") +
                tr("This stick also has a OneLibrary database. Players that read "
                   "it, such as the XDJ-AZ, will not see this change.");
    }
    auto* pPanel = new SavePanel(m_pSkinWidget, what, [this, request](bool save) {
        // After the panel has gone
        QTimer::singleShot(0, this, [this, request, save] {
            m_asking = false;
            if (save) {
                run(request);
            }
            showNext();
        });
    });
    pPanel->show();
}

void StickWriter::run(const Request& request) {
    // Not when the stick was pulled meanwhile
    if (!QFileInfo(request.stickPath).isDir()) {
        notify(tr("The USB is gone, nothing was saved"), true);
        return;
    }
    const QString error = request.write(this);
    if (error.isEmpty()) {
        notify(tr("Saved to USB"), false);
    } else {
        qWarning() << "Saving to" << request.stickPath << "failed:" << error;
        notify(tr("Not saved: %1").arg(error), true);
    }
}

void StickWriter::notify(const QString& text, bool error) {
    if (!m_pSkinWidget) {
        return;
    }
    auto* pNotice = new QLabel(text, m_pSkinWidget, Qt::ToolTip | Qt::FramelessWindowHint);
    pNotice->setAttribute(Qt::WA_DeleteOnClose);
    pNotice->setObjectName(error ? QStringLiteral("SaveNoticeError")
                                 : QStringLiteral("SaveNotice"));
    pNotice->adjustSize();
    QWidget* const pWindow = m_pSkinWidget->window();
    pNotice->move(pWindow->mapToGlobal(
            QPoint((pWindow->width() - pNotice->width()) / 2, 60)));
    pNotice->show();
    QTimer::singleShot(kNoticeMillis, pNotice, &QWidget::close);
}

QString StickWriter::backup(const QString& stickPath, const QString& filePath) {
    const QDir stick(stickPath);
    const QString relative = stick.relativeFilePath(filePath);
    const QString key = stick.absolutePath() + QChar('|') + relative;
    if (m_backedUp.contains(key) || !QFileInfo::exists(filePath)) {
        m_backedUp.insert(key);
        return {};
    }
    QDir backups(stick.filePath(kBackupFolder));
    const QString target = backups.filePath(m_session + QChar('/') + relative);
    if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
        return tr("no room for a backup");
    }
    QFile::remove(target);
    if (!QFile::copy(filePath, target)) {
        return tr("no backup could be made");
    }
    m_backedUp.insert(key);
    // Keep the newest sessions only. Their names sort by time.
    QStringList sessions = backups.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    while (sessions.size() > kKeptSessions && sessions.first() != m_session) {
        QDir(backups.filePath(sessions.takeFirst())).removeRecursively();
    }
    return {};
}

QString StickWriter::replaceFile(
        const QString& stickPath, const QString& filePath, const QByteArray& content) {
    if (!QFileInfo(filePath).absoluteFilePath().startsWith(QDir(stickPath).absolutePath())) {
        return tr("not on the USB");
    }
    if (const QString error = backup(stickPath, filePath); !error.isEmpty()) {
        return error;
    }
    QDir().mkpath(QFileInfo(filePath).absolutePath());
    // Written beside it, then put in its place in one step
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return tr("the USB cannot be written to");
    }
    if (file.write(content) != content.size()) {
        file.cancelWriting();
        return tr("the USB is full");
    }
    if (!file.commit()) {
        return tr("the file could not be replaced");
    }
    return {};
}
