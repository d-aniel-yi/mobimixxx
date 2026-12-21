#pragma once

#include <QStringList>
#include <QWidget>

#include "widget/wbasewidget.h"

/// mobimixxx: the Playlist Banks of a player. Four places for playlists, to
/// reach them without going through the folders. A grey one takes the
/// playlist that is chosen; the bin, then a bank, empties it.
class WPlaylistBank : public QWidget, public WBaseWidget {
    Q_OBJECT
  public:
    static constexpr int kBanks = 4;

    explicit WPlaylistBank(QWidget* pParent = nullptr);

    /// Empty for a bank that holds nothing, or whose playlist is not on the stick
    void setNames(const QStringList& names);

  signals:
    void touched(int bank);
    void removeRequested(int bank);

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    // Quick touches one after another are each a touch
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override {
        mousePressEvent(pEvent);
    }

  private:
    QRect cell(int index) const;

    QStringList m_names;
    bool m_removing{false};
};
