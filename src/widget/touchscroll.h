#pragma once

#include <QBasicTimer>
#include <QElapsedTimer>
#include <QEvent>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <functional>

class QAbstractScrollArea;

/// mobimixxx: lets a finger scroll a list. A swipe moves it and lets it glide
/// on, a touch stops it, a tap counts as a click and two taps as a double
/// click. Where the list says so, a finger that rests is a held mouse button.
/// The mouse works as before.
class TouchScroll : public QObject {
    Q_OBJECT
  public:
    /// Belongs to `pArea` from now on
    explicit TouchScroll(QAbstractScrollArea* pArea);

    /// Where resting a finger holds the mouse button down, in the coordinates
    /// of the viewport
    void setHoldArea(std::function<bool(const QPoint&)> holdArea) {
        m_holdArea = std::move(holdArea);
    }

    /// Called for every touch, before it can give a widget the focus
    static void noteTouch(QEvent::Type type);
    /// Whether a finger is down, or was a moment ago
    static bool touchedLately();

    /// Of `pArea`, if it has one
    static TouchScroll* of(const QAbstractScrollArea* pArea);

  protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;
    void timerEvent(QTimerEvent* pEvent) override;

  private:
    enum class State {
        Idle,
        Touched,
        Swiping,
        Holding,
        // A second finger came, or this touch only stopped the list
        Ignoring,
    };

    bool takesTouchAt(const QPoint& position) const;
    void begin(const QPointF& position);
    void move(const QPointF& position);
    void end();
    void cancel();
    void tap();
    void glide();
    void scrollBy(double pixels);
    void sendMouse(QEvent::Type type, const QPoint& position);

    QAbstractScrollArea* const m_pArea;
    std::function<bool(const QPoint&)> m_holdArea;
    State m_state{State::Idle};
    Qt::Orientation m_orientation{Qt::Vertical};
    QPointF m_start;
    QPointF m_last;
    // Pixels per second, positive towards the end of the list
    double m_velocity{0};
    // Of the glide that this touch stopped
    double m_stoppedVelocity{0};
    // What is left of a pixel after scrolling
    double m_remainder{0};
    QElapsedTimer m_sinceMove;
    QElapsedTimer m_sinceTouch;
    QElapsedTimer m_sinceTap;
    QElapsedTimer m_sinceGlide;
    QPoint m_lastTap;
    QBasicTimer m_holdTimer;
    QBasicTimer m_glideTimer;
};
