#pragma once

#include <QFrame>
#include <QString>

/// mobimixxx: the result of CHECK USB STICK, over the screen below the top
/// bar: a summary, then each thing to look at, by kind.
class StickCheckPanel : public QFrame {
    Q_OBJECT
  public:
    /// `report` is the check as text (its first lines the summary), `saved`
    /// where it was saved on this computer
    static void open(QWidget* pSkinWidget,
            const QString& title,
            const QString& report,
            bool problems,
            const QString& saved);

  private:
    StickCheckPanel(QWidget* pSkinWidget,
            const QString& title,
            const QString& report,
            bool problems,
            const QString& saved);
};
