#include "widget/touchscroll.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTimerEvent>
#include <QTouchEvent>
#include <algorithm>
#include <cmath>

#include "moc_touchscroll.cpp"

namespace {

// A finger is never quite still, so this far does not count as a swipe
constexpr double kSwipePixels = 12;
constexpr int kHoldMillis = 220;
constexpr int kDoubleTapMillis = 450;
constexpr int kDoubleTapPixels = 40;
constexpr int kGlideTickMillis = 12;
// The speed falls to a third in this time
constexpr double kGlideSeconds = 0.4;
constexpr double kSlowestGlide = 25;
constexpr double kFastestGlide = 12000;
// A finger that rested before it was lifted does not throw the list
constexpr int kRestMillis = 80;
// How long after a touch Windows may still send it again as a mouse event
constexpr int kMouseCopyMillis = 1000;

QElapsedTimer s_sinceAnyTouch;
bool s_anyTouch = false;

} // namespace

TouchScroll::TouchScroll(QAbstractScrollArea* pArea)
        : QObject(pArea),
          m_pArea(pArea) {
    pArea->viewport()->setAttribute(Qt::WA_AcceptTouchEvents);
    pArea->viewport()->installEventFilter(this);
}

// static
TouchScroll* TouchScroll::of(const QAbstractScrollArea* pArea) {
    return pArea->findChild<TouchScroll*>(QString(), Qt::FindDirectChildrenOnly);
}

// static
void TouchScroll::noteTouch(QEvent::Type type) {
    s_anyTouch = type == QEvent::TouchBegin || type == QEvent::TouchUpdate;
    s_sinceAnyTouch.start();
}

// static
bool TouchScroll::touchedLately() {
    // Tests without a touch screen can make every click count as a touch
    static const bool kTestTouch = qEnvironmentVariableIsSet("MOBIMIXXX_TEST_TOUCH");
    return kTestTouch || s_anyTouch ||
            (s_sinceAnyTouch.isValid() && s_sinceAnyTouch.elapsed() < kDoubleTapMillis);
}

bool TouchScroll::eventFilter(QObject* pObject, QEvent* pEvent) {
    switch (pEvent->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel: {
        auto* pTouch = static_cast<QTouchEvent*>(pEvent);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        if (pTouch->deviceType() != QInputDevice::DeviceType::TouchScreen) {
            break;
        }
        const auto& points = pTouch->points();
        const QPointF position = points.isEmpty() ? m_last : points.first().position();
#else
        if (pTouch->device() && pTouch->device()->type() != QTouchDevice::TouchScreen) {
            break;
        }
        const auto& points = pTouch->touchPoints();
        const QPointF position = points.isEmpty() ? m_last : points.first().pos();
#endif
        if (pEvent->type() == QEvent::TouchBegin) {
            if (!takesTouchAt(position.toPoint())) {
                break;
            }
            begin(position);
        } else if (m_state == State::Idle) {
            break;
        } else if (pEvent->type() == QEvent::TouchCancel) {
            cancel();
        } else if (points.size() > 1) {
            cancel();
            m_state = State::Ignoring;
        } else {
            move(position);
            if (pEvent->type() == QEvent::TouchEnd) {
                end();
            }
        }
        m_sinceTouch.start();
        pEvent->accept();
        return true;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
        // Windows sends every touch as mouse events too
        if (static_cast<QMouseEvent*>(pEvent)->source() == Qt::MouseEventSynthesizedBySystem &&
                m_sinceTouch.isValid() && m_sinceTouch.elapsed() < kMouseCopyMillis) {
            return true;
        }
        break;
    case QEvent::ContextMenu:
        if (m_sinceTouch.isValid() && m_sinceTouch.elapsed() < kMouseCopyMillis) {
            return true;
        }
        break;
    case QEvent::Wheel:
        m_glideTimer.stop();
        break;
    case QEvent::Hide:
        cancel();
        m_glideTimer.stop();
        break;
    default:
        break;
    }
    return QObject::eventFilter(pObject, pEvent);
}

bool TouchScroll::takesTouchAt(const QPoint& position) const {
    // Sliders and the like need the movement of the finger themselves
    const bool list = qobject_cast<QAbstractItemView*>(m_pArea) != nullptr;
    for (QWidget* pWidget = m_pArea->viewport()->childAt(position);
            pWidget && pWidget != m_pArea->viewport();
            pWidget = pWidget->parentWidget()) {
        if (list || qobject_cast<QAbstractButton*>(pWidget) ||
                qobject_cast<QAbstractSlider*>(pWidget) ||
                qobject_cast<QAbstractSpinBox*>(pWidget) ||
                qobject_cast<QComboBox*>(pWidget) ||
                qobject_cast<QLineEdit*>(pWidget) ||
                qobject_cast<QAbstractScrollArea*>(pWidget)) {
            return false;
        }
    }
    return true;
}

void TouchScroll::begin(const QPointF& position) {
    m_stoppedVelocity = m_glideTimer.isActive() ? m_velocity : 0;
    m_glideTimer.stop();
    m_state = State::Touched;
    m_start = position;
    m_last = position;
    m_velocity = 0;
    m_remainder = 0;
    m_sinceMove.start();
    if (m_stoppedVelocity == 0 && m_holdArea && m_holdArea(position.toPoint())) {
        m_holdTimer.start(kHoldMillis, this);
    }
}

void TouchScroll::move(const QPointF& position) {
    if (m_state == State::Touched) {
        const QPointF moved = position - m_start;
        if (std::max(std::abs(moved.x()), std::abs(moved.y())) < kSwipePixels) {
            return;
        }
        m_holdTimer.stop();
        m_state = State::Swiping;
        m_orientation = std::abs(moved.x()) > std::abs(moved.y()) ? Qt::Horizontal : Qt::Vertical;
        // Do not jump by what it took to tell that this is a swipe
        m_last = position;
        m_sinceMove.start();
        return;
    }
    if (m_state != State::Swiping) {
        return;
    }
    const QPointF moved = m_last - position;
    const double pixels = m_orientation == Qt::Horizontal ? moved.x() : moved.y();
    if (pixels == 0) {
        return;
    }
    const double seconds = std::max<qint64>(m_sinceMove.restart(), 1) / 1000.0;
    // Smooth over about 40 ms, as touches come in uneven steps
    const double weight = std::min(1.0, seconds / 0.04);
    m_velocity += weight * (pixels / std::max(seconds, 0.004) - m_velocity);
    m_last = position;
    scrollBy(pixels);
}

void TouchScroll::end() {
    m_holdTimer.stop();
    const State state = m_state;
    m_state = State::Idle;
    if (state == State::Holding) {
        sendMouse(QEvent::MouseButtonRelease, m_start.toPoint());
    } else if (state == State::Touched) {
        if (m_stoppedVelocity == 0) {
            tap();
        }
    } else if (state == State::Swiping && m_sinceMove.elapsed() < kRestMillis) {
        // Swiping again and again goes faster through a long list
        if (m_stoppedVelocity * m_velocity > 0) {
            m_velocity += m_stoppedVelocity;
        }
        m_velocity = std::clamp(m_velocity, -kFastestGlide, kFastestGlide);
        m_sinceGlide.start();
        m_glideTimer.start(kGlideTickMillis, Qt::PreciseTimer, this);
    }
}

void TouchScroll::cancel() {
    m_holdTimer.stop();
    if (m_state == State::Holding) {
        sendMouse(QEvent::MouseButtonRelease, m_start.toPoint());
    }
    m_state = State::Idle;
}

void TouchScroll::tap() {
    const QPoint position = m_start.toPoint();
    if (m_pArea->focusPolicy() & Qt::ClickFocus) {
        m_pArea->setFocus(Qt::MouseFocusReason);
    }
    const bool second = m_sinceTap.isValid() && m_sinceTap.elapsed() < kDoubleTapMillis &&
            (position - m_lastTap).manhattanLength() < kDoubleTapPixels;
    sendMouse(QEvent::MouseButtonPress, position);
    if (second) {
        m_sinceTap.invalidate();
        sendMouse(QEvent::MouseButtonDblClick, position);
    } else {
        m_sinceTap.start();
        m_lastTap = position;
    }
    sendMouse(QEvent::MouseButtonRelease, position);
}

void TouchScroll::timerEvent(QTimerEvent* pEvent) {
    if (pEvent->timerId() == m_holdTimer.timerId()) {
        m_holdTimer.stop();
        if (m_state == State::Touched) {
            m_state = State::Holding;
            sendMouse(QEvent::MouseButtonPress, m_start.toPoint());
        }
    } else if (pEvent->timerId() == m_glideTimer.timerId()) {
        glide();
    }
}

void TouchScroll::glide() {
    const double seconds = m_sinceGlide.restart() / 1000.0;
    scrollBy(m_velocity * seconds);
    m_velocity *= std::exp(-seconds / kGlideSeconds);
    const auto* pBar = m_orientation == Qt::Horizontal ? m_pArea->horizontalScrollBar()
                                                       : m_pArea->verticalScrollBar();
    const bool atEnd = m_velocity > 0 ? pBar->value() >= pBar->maximum()
                                      : pBar->value() <= pBar->minimum();
    if (atEnd || std::abs(m_velocity) < kSlowestGlide) {
        m_glideTimer.stop();
    }
}

void TouchScroll::scrollBy(double pixels) {
    auto* pBar = m_orientation == Qt::Horizontal ? m_pArea->horizontalScrollBar()
                                                 : m_pArea->verticalScrollBar();
    m_remainder += pixels;
    const int whole = static_cast<int>(m_remainder);
    m_remainder -= whole;
    pBar->setValue(pBar->value() + whole);
}

void TouchScroll::sendMouse(QEvent::Type type, const QPoint& position) {
    QWidget* const pViewport = m_pArea->viewport();
    QWidget* const pChild = pViewport->childAt(position);
    QWidget* const pTarget = pChild ? pChild : pViewport;
    QMouseEvent event(type,
            pTarget->mapFrom(pViewport, position),
            pViewport->mapToGlobal(position),
            Qt::LeftButton,
            type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
            Qt::NoModifier);
    QApplication::sendEvent(pTarget, &event);
}
