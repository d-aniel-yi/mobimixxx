#pragma once

#include <QFrame>
#include <QPointer>

class QLineEdit;

/// mobimixxx: the on-screen keyboard of a player, for searching. It types
/// into a line edit without taking the focus from it, and goes away with DONE.
class TouchKeyboard : public QFrame {
    Q_OBJECT
  public:
    /// Shows the keyboard at the bottom of the skin, typing into `pTarget`
    static void showFor(QLineEdit* pTarget);

  private:
    explicit TouchKeyboard(QWidget* pSkin);
    void press(const QString& key);
    void place();

    QPointer<QLineEdit> m_pTarget;
};
