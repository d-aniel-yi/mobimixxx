#include "widget/trackinfopanel.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <cmath>
#include <memory>

#include "mixer/playerinfo.h"
#include "moc_trackinfopanel.cpp"
#include "track/keyutils.h"
#include "track/track.h"

namespace {

constexpr int kDecks = 4;
constexpr int kTopBarHeight = 48;

QString orDash(const QString& text) {
    return text.trimmed().isEmpty() ? QStringLiteral("\u2013") : text;
}

} // namespace

// static
void TrackInfoPanel::open(
        QWidget* pSkinWidget, int deck, JumpFunction jump, RateFunction rate) {
    auto* pPanel = new TrackInfoPanel(
            pSkinWidget, deck, TrackPointer(), std::move(jump), std::move(rate));
    pPanel->show();
}

// static
void TrackInfoPanel::openTrack(QWidget* pSkinWidget,
        const TrackPointer& pTrack,
        JumpFunction jump,
        RateFunction rate) {
    auto* pPanel = new TrackInfoPanel(pSkinWidget, 0, pTrack, std::move(jump), std::move(rate));
    pPanel->show();
}

TrackInfoPanel::TrackInfoPanel(QWidget* pSkinWidget,
        int deck,
        TrackPointer pBrowseTrack,
        JumpFunction jump,
        RateFunction rate)
        : QFrame(pSkinWidget, Qt::Popup) {
    QWidget* const pWindow = pSkinWidget->window();
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName(QStringLiteral("TrackInfo"));
    // Over the screen below the top bar, as on a player
    const QRect area = pWindow->rect().adjusted(0, kTopBarHeight, 0, 0);
    setGeometry(QRect(pWindow->mapToGlobal(area.topLeft()), area.size()));

    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(24, 12, 24, 16);
    pLayout->setSpacing(10);

    // Decks to switch between, and a way back
    auto* pBar = new QHBoxLayout();
    pBar->setSpacing(6);
    auto* pCaption = new QLabel(tr("INFO"), this);
    pCaption->setObjectName(QStringLiteral("TrackInfoCaption"));
    pBar->addWidget(pCaption);
    pBar->addSpacing(16);
    if (pBrowseTrack) {
        // The track chosen on the browse screen
        auto* pBrowse = new QPushButton(tr("BROWSE"), this);
        pBrowse->setObjectName(QStringLiteral("TrackInfoDeckOn"));
        pBrowse->setFixedSize(112, 48);
        pBrowse->setFocusPolicy(Qt::NoFocus);
        pBar->addWidget(pBrowse);
    }
    for (int other = 1; other <= kDecks; ++other) {
        auto* pButton = new QPushButton(tr("DECK %1").arg(other), this);
        pButton->setObjectName(other == deck ? QStringLiteral("TrackInfoDeckOn")
                                             : QStringLiteral("TrackInfoDeck"));
        pButton->setFixedSize(112, 48);
        pButton->setFocusPolicy(Qt::NoFocus);
        connect(pButton, &QPushButton::clicked, this, [this, pSkinWidget, other, jump, rate] {
            close();
            open(pSkinWidget, other, jump, rate);
        });
        pBar->addWidget(pButton);
    }
    pBar->addStretch();
    auto* pClose = new QPushButton(QStringLiteral("\u25C0  ") + tr("BACK"), this);
    pClose->setObjectName(QStringLiteral("TrackInfoDeck"));
    pClose->setFixedSize(130, 48);
    pClose->setFocusPolicy(Qt::NoFocus);
    connect(pClose, &QPushButton::clicked, this, &QWidget::close);
    pBar->addWidget(pClose);
    pLayout->addLayout(pBar);

    const QString group = QStringLiteral("[Channel%1]").arg(deck);
    const TrackPointer pTrack = pBrowseTrack
            ? pBrowseTrack
            : PlayerInfo::instance().getTrackInfo(group);
    if (!pTrack) {
        auto* pEmpty = new QLabel(tr("No track on deck %1").arg(deck), this);
        pEmpty->setObjectName(QStringLiteral("TrackInfoTitle"));
        pLayout->addWidget(pEmpty);
        pLayout->addStretch();
        return;
    }

    auto* pTitle = new QLabel(orDash(pTrack->getTitle()), this);
    pTitle->setObjectName(QStringLiteral("TrackInfoTitle"));
    pLayout->addWidget(pTitle);

    auto* pGrid = new QGridLayout();
    pGrid->setHorizontalSpacing(16);
    pGrid->setVerticalSpacing(6);
    int row = 0;
    const auto add = [&](const QString& caption,
                             const QString& text,
                             std::optional<Jump> to = std::nullopt,
                             const QVariant& value = QVariant()) {
        auto* pCaptionLabel = new QLabel(caption, this);
        pCaptionLabel->setObjectName(QStringLiteral("TrackInfoField"));
        const int column = (row % 2) * 2;
        pGrid->addWidget(pCaptionLabel, row / 2, column);
        if (to && jump && value.isValid() && !text.trimmed().isEmpty()) {
            // Touch to see the tracks that share it
            auto* pButton = new QPushButton(text + QStringLiteral("  \u203A"), this);
            pButton->setObjectName(QStringLiteral("TrackInfoJump"));
            pButton->setMinimumHeight(48);
            pButton->setFocusPolicy(Qt::NoFocus);
            connect(pButton, &QPushButton::clicked, this, [this, jump, to, value] {
                close();
                jump(*to, value);
            });
            pGrid->addWidget(pButton, row / 2, column + 1);
        } else {
            auto* pValue = new QLabel(orDash(text), this);
            pValue->setObjectName(QStringLiteral("TrackInfoValue"));
            pValue->setMinimumHeight(48);
            pGrid->addWidget(pValue, row / 2, column + 1);
        }
        ++row;
    };

    const auto key = pTrack->getKeys().getGlobalKey();
    const double bpm = pTrack->getBpm();
    add(tr("ARTIST"), pTrack->getArtist(), Jump::Artist, pTrack->getArtist());
    add(tr("ALBUM"), pTrack->getAlbum(), Jump::Album, pTrack->getAlbum());
    add(tr("GENRE"), pTrack->getGenre(), Jump::Genre, pTrack->getGenre());
    add(tr("BPM"),
            bpm > 0 ? QString::number(bpm, 'f', 1) : QString(),
            Jump::Bpm,
            bpm > 0 ? QVariant(static_cast<int>(bpm)) : QVariant());
    add(tr("KEY"),
            key != mixxx::track::io::key::INVALID ? KeyUtils::keyToString(key) : QString(),
            Jump::Key,
            key != mixxx::track::io::key::INVALID ? QVariant(static_cast<int>(key))
                                                  : QVariant());
    add(tr("TIME"), pTrack->getDurationText(mixxx::Duration::Precision::SECONDS));
    {
        // Touch a star to rate; the same star again clears the rating
        constexpr int kStars = 5;
        auto* pCaptionLabel = new QLabel(tr("RATING"), this);
        pCaptionLabel->setObjectName(QStringLiteral("TrackInfoField"));
        const int column = (row % 2) * 2;
        pGrid->addWidget(pCaptionLabel, row / 2, column);
        auto* pStars = new QHBoxLayout();
        pStars->setSpacing(0);
        auto buttons = std::make_shared<QList<QPushButton*>>();
        const auto show = [buttons](int rating) {
            for (int star = 0; star < buttons->size(); ++star) {
                buttons->at(star)->setText(QChar(star < rating ? 0x2605 : 0x2606));
            }
        };
        for (int star = 1; star <= kStars; ++star) {
            auto* pButton = new QPushButton(this);
            pButton->setObjectName(QStringLiteral("TrackInfoStar"));
            pButton->setFixedSize(48, 48);
            pButton->setFocusPolicy(Qt::NoFocus);
            pButton->setEnabled(static_cast<bool>(rate));
            connect(pButton, &QPushButton::clicked, this, [pTrack, rate, show, star] {
                const int rating = pTrack->getRating() == star ? 0 : star;
                show(rating);
                rate(pTrack, rating);
            });
            buttons->append(pButton);
            pStars->addWidget(pButton);
        }
        pStars->addStretch();
        show(pTrack->getRating());
        pGrid->addLayout(pStars, row / 2, column + 1);
        ++row;
    }
    add(tr("YEAR"), pTrack->getYear());
    add(tr("FILE"),
            QStringLiteral("%1  %2 kbps  %3 kHz")
                    .arg(pTrack->getType().toUpper())
                    .arg(pTrack->getBitrate())
                    .arg(pTrack->getSampleRate().value() / 1000.0, 0, 'f', 1));
    add(tr("COMMENT"), pTrack->getComment());
    pGrid->setColumnStretch(1, 1);
    pGrid->setColumnStretch(3, 1);
    pLayout->addLayout(pGrid);
    pLayout->addStretch();
}
