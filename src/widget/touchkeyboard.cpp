#include "widget/touchkeyboard.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "moc_touchkeyboard.cpp"

namespace {

const char* const kRows[] = {
        "1234567890",
        "QWERTYUIOP",
        "ASDFGHJKL",
        "ZXCVBNM",
};
const QString kBackspace = QStringLiteral("\u232B");
const QString kSpace = QStringLiteral("SPACE");
const QString kClear = QStringLiteral("CLEAR");
const QString kDone = QStringLiteral("DONE");
constexpr int kKeyHeight = 58;
constexpr int kHeight = 5 * kKeyHeight + 6 * 6;

} // namespace

// static
void TouchKeyboard::showFor(QLineEdit* pTarget) {
    if (!pTarget) {
        return;
    }
    // In the skin's own widget, under the window, so that the skin's style
    // sheet reaches the keys
    QWidget* pSkin = pTarget;
    while (pSkin->parentWidget() && !pSkin->parentWidget()->isWindow()) {
        pSkin = pSkin->parentWidget();
    }
    auto* pKeyboard = pSkin->findChild<TouchKeyboard*>(QString(), Qt::FindDirectChildrenOnly);
    if (!pKeyboard) {
        pKeyboard = new TouchKeyboard(pSkin);
    }
    pKeyboard->m_pTarget = pTarget;
    pKeyboard->place();
    pKeyboard->show();
    pKeyboard->raise();
}

TouchKeyboard::TouchKeyboard(QWidget* pSkin)
        : QFrame(pSkin) {
    setObjectName(QStringLiteral("TouchKeyboard"));
    setAttribute(Qt::WA_StyledBackground);
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(8, 6, 8, 6);
    pLayout->setSpacing(6);
    const auto key = [this](const QString& text, int stretch, QHBoxLayout* pRow) {
        auto* pButton = new QPushButton(text, this);
        pButton->setObjectName(text.size() > 1 ? QStringLiteral("TouchKeyWide")
                                               : QStringLiteral("TouchKey"));
        // The search box keeps the focus
        pButton->setFocusPolicy(Qt::NoFocus);
        pButton->setFixedHeight(kKeyHeight);
        pButton->setAutoRepeat(text == kBackspace);
        connect(pButton, &QPushButton::clicked, this, [this, text] { press(text); });
        pRow->addWidget(pButton, stretch);
    };
    int row = 0;
    for (const char* letters : kRows) {
        auto* pRow = new QHBoxLayout();
        pRow->setSpacing(6);
        // Rows step in, as on a keyboard
        pRow->addStretch(row);
        for (const char* letter = letters; *letter; ++letter) {
            key(QString(QChar::fromLatin1(*letter)), 2, pRow);
        }
        if (row == 3) {
            key(kBackspace, 3, pRow);
        }
        pRow->addStretch(row == 3 ? 0 : row);
        pLayout->addLayout(pRow);
        ++row;
    }
    auto* pBottom = new QHBoxLayout();
    pBottom->setSpacing(6);
    key(kClear, 3, pBottom);
    key(kSpace, 8, pBottom);
    key(kDone, 3, pBottom);
    pLayout->addLayout(pBottom);
}

void TouchKeyboard::place() {
    const QRect area = parentWidget()->rect();
    setGeometry(0, area.height() - kHeight, area.width(), kHeight);
}

void TouchKeyboard::press(const QString& key) {
    if (key == kDone || !m_pTarget) {
        hide();
        if (m_pTarget) {
            m_pTarget->clearFocus();
        }
        return;
    }
    if (key == kBackspace) {
        m_pTarget->backspace();
    } else if (key == kClear) {
        m_pTarget->clear();
    } else if (key == kSpace) {
        m_pTarget->insert(QStringLiteral(" "));
    } else {
        m_pTarget->insert(key.toLower());
    }
    m_pTarget->setFocus();
}
