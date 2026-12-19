#pragma once

#include <QFrame>
#include <QList>
#include <QString>
#include <functional>

/// mobimixxx: a panel with big buttons to choose a value with a finger. Opens
/// next to what was touched and closes with the choice or a touch beside it.
class ChoicePanel : public QFrame {
    Q_OBJECT
  public:
    struct Choice {
        QString text;
        bool current{false};
        bool marked{false};
    };

    static void open(QWidget* pBeside,
            const QRect& touched,
            const QString& title,
            const QList<Choice>& choices,
            int columns,
            std::function<void(int)> chosen);

  private:
    explicit ChoicePanel(QWidget* pParent);
};
