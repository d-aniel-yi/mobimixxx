#pragma once

#include <QCache>
#include <QImage>
#include <QPixmap>
#include <QSet>
#include <QThreadPool>

#include "library/tabledelegates/tableitemdelegate.h"

namespace mixxx {
namespace rekordbox {

/// mobimixxx: a picture of the whole track from the small waveform that
/// rekordbox saved next to the `.DAT` file at `anlzPath`. Uses the three band
/// one, the colour one or the plain one, in that order. Null if there is none.
QImage readPreview(const QString& anlzPath);

} // namespace rekordbox
} // namespace mixxx

/// mobimixxx: the Preview column of the track list, with the waveform and the
/// artwork from the stick. Both are read in the background, one at a time, so
/// that scrolling never waits for the stick.
class RekordboxPreviewDelegate : public TableItemDelegate {
    Q_OBJECT
  public:
    RekordboxPreviewDelegate(QTableView* pTableView, int analyzeColumn, int artworkColumn);
    ~RekordboxPreviewDelegate() override;

    void paintItem(QPainter* pPainter,
            const QStyleOptionViewItem& option,
            const QModelIndex& index) const override;

  signals:
    /// The waveform is held down at `fraction` of its width
    void pressed(const QModelIndex& index, double fraction);
    void released();

  protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

  private:
    struct Entry {
        QPixmap waveform;
        QPixmap artwork;
    };
    const Entry* find(const QString& anlzPath, const QString& artworkPath) const;

    const int m_analyzeColumn;
    const int m_artworkColumn;
    mutable QCache<QString, Entry> m_cache;
    mutable QSet<QString> m_pending;
    mutable QThreadPool m_pool;
    /// Where in the track `position` in the viewport is, or -1 next to a waveform
    double fractionAt(const QPoint& position) const;

    bool m_pressed{false};
};
