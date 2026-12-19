#include "widget/choicepanel.h"

#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <algorithm>

#include "moc_choicepanel.cpp"

ChoicePanel::ChoicePanel(QWidget* pParent)
        : QFrame(pParent, Qt::Popup) {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName(QStringLiteral("ChoicePanel"));
}

// static
void ChoicePanel::open(QWidget* pBeside,
        const QRect& touched,
        const QString& title,
        const QList<Choice>& choices,
        int columns,
        std::function<void(int)> chosen) {
    auto* pPanel = new ChoicePanel(pBeside);
    auto* pLayout = new QGridLayout(pPanel);
    pLayout->setContentsMargins(10, 8, 10, 10);
    pLayout->setSpacing(6);
    auto* pTitle = new QLabel(title, pPanel);
    pTitle->setObjectName(QStringLiteral("ChoiceTitle"));
    pLayout->addWidget(pTitle, 0, 0, 1, columns);
    for (int i = 0; i < choices.size(); ++i) {
        const Choice& choice = choices[i];
        auto* pButton = new QPushButton(choice.text, pPanel);
        pButton->setObjectName(choice.current
                        ? QStringLiteral("ChoiceCurrent")
                        : (choice.marked ? QStringLiteral("ChoiceMarked")
                                         : QStringLiteral("Choice")));
        pButton->setFixedSize(84, 64);
        pButton->setFocusPolicy(Qt::NoFocus);
        connect(pButton, &QPushButton::clicked, pPanel, [pPanel, chosen, i] {
            pPanel->close();
            chosen(i);
        });
        pLayout->addWidget(pButton, 1 + i / columns, i % columns);
    }
    pPanel->adjustSize();
    // To the right, but on the screen
    QPoint position = pBeside->mapToGlobal(QPoint(touched.right() + 4, touched.top()));
    if (const QScreen* pScreen = pBeside->screen()) {
        const QRect area = pScreen->geometry();
        position.setX(std::clamp(position.x(),
                area.left(),
                std::max(area.left(), area.right() - pPanel->width())));
        position.setY(std::clamp(position.y(),
                area.top(),
                std::max(area.top(), area.bottom() - pPanel->height())));
    }
    pPanel->move(position);
    pPanel->show();
}
