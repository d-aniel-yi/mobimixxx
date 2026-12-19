#include "library/rekordbox/rekordboxpreview.h"

#include <rekordbox_anlz.h>

#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QTableView>
#include <algorithm>
#include <array>
#include <exception>
#include <fstream>
#include <vector>

#include "moc_rekordboxpreview.cpp"
#include "widget/touchscroll.h"

namespace {

constexpr int kImageWidth = 400;
constexpr int kImageHeight = 80;
constexpr int kArtworkSize = 120;
constexpr int kCachedTracks = 600;

// The same colours as the waveforms of the decks
const QColor kLow(0x1F, 0x5F, 0xE0);
const QColor kMid(0xE0, 0x8A, 0x1E);
const QColor kHigh(0xF4, 0xF6, 0xFA);

/// Bars that are drawn on top of each other
struct Column {
    std::array<double, 3> heights{};
    std::array<QColor, 3> colors{kLow, kMid, kHigh};
};

int byteAt(const std::string& data, std::size_t index) {
    return static_cast<unsigned char>(data[index]);
}

/// Higher is better. 0 if the file has no small waveform.
int readColumns(const QString& path, std::vector<Column>* pColumns) {
    if (!QFileInfo(path).isFile()) {
        return 0;
    }
#ifdef __WINDOWS__
    std::ifstream ifs(path.toStdWString(), std::ifstream::binary);
#else
    std::ifstream ifs(path.toStdString(), std::ifstream::binary);
#endif
    kaitai::kstream ks(&ifs);
    rekordbox_anlz_t anlz(&ks);
    int best = 0;
    for (const auto& section : *anlz.sections()) {
        std::vector<Column> columns;
        int quality = 0;
        switch (section->fourcc()) {
        case rekordbox_anlz_t::SECTION_TAGS_WAVE_3BAND_PREVIEW: {
            auto* pTag = static_cast<rekordbox_anlz_t::wave_3band_preview_tag_t*>(section->body());
            const std::string data = pTag->entries();
            if (pTag->len_entry_bytes() != 3) {
                break;
            }
            quality = 3;
            for (std::size_t i = 0; i + 2 < data.size(); i += 3) {
                // Stored in the order mid, high, low. The high band is stored
                // much louder than a player shows it, see rekordboxwaveform.cpp
                Column column;
                column.heights = {byteAt(data, i + 2) * 1.0,
                        byteAt(data, i) * 0.75,
                        byteAt(data, i + 1) * 0.15};
                columns.push_back(column);
            }
            break;
        }
        case rekordbox_anlz_t::SECTION_TAGS_WAVE_COLOR_PREVIEW: {
            auto* pTag = static_cast<rekordbox_anlz_t::wave_color_preview_tag_t*>(section->body());
            const std::string data = pTag->entries();
            if (pTag->len_entry_bytes() != 6) {
                break;
            }
            quality = 2;
            for (std::size_t i = 0; i + 5 < data.size(); i += 6) {
                const int red = byteAt(data, i + 3);
                const int green = byteAt(data, i + 4);
                const int blue = byteAt(data, i + 5);
                const int peak = std::max({red, green, blue});
                Column column;
                column.heights = {static_cast<double>(peak), 0, 0};
                if (peak > 0) {
                    column.colors[0] = QColor(
                            red * 255 / peak, green * 255 / peak, blue * 255 / peak);
                }
                columns.push_back(column);
            }
            break;
        }
        case rekordbox_anlz_t::SECTION_TAGS_WAVE_PREVIEW: {
            auto* pTag = static_cast<rekordbox_anlz_t::wave_preview_tag_t*>(section->body());
            const std::string data = pTag->data();
            quality = 1;
            for (std::size_t i = 0; i < data.size(); ++i) {
                Column column;
                column.heights = {static_cast<double>(byteAt(data, i) & 0x1F), 0, 0};
                columns.push_back(column);
            }
            break;
        }
        default:
            break;
        }
        if (quality > best && !columns.empty()) {
            best = quality;
            *pColumns = std::move(columns);
        }
    }
    return best;
}

QImage draw(const std::vector<Column>& columns) {
    double peak = 0;
    for (const auto& column : columns) {
        peak = std::max(peak, *std::max_element(column.heights.begin(), column.heights.end()));
    }
    QImage image(kImageWidth, kImageHeight, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (peak <= 0) {
        return image;
    }
    QPainter painter(&image);
    const auto count = static_cast<int>(columns.size());
    for (int x = 0; x < kImageWidth; ++x) {
        // The loudest of the columns that fall on this pixel
        const int first = x * count / kImageWidth;
        const int last = std::max(first + 1, (x + 1) * count / kImageWidth);
        const Column* pColumn = &columns[first];
        for (int i = first; i < last; ++i) {
            if (columns[i].heights[0] > pColumn->heights[0]) {
                pColumn = &columns[i];
            }
        }
        for (std::size_t band = 0; band < pColumn->heights.size(); ++band) {
            const int height = static_cast<int>(
                    pColumn->heights[band] / peak * (kImageHeight - 2));
            if (height > 0) {
                painter.fillRect(x,
                        kImageHeight - height,
                        1,
                        height,
                        pColumn->colors[band]);
            }
        }
    }
    return image;
}

QImage readArtwork(const QString& path) {
    if (path.isEmpty()) {
        return {};
    }
    // rekordbox 6 and later add a larger one next to the one in its database
    const int dot = path.lastIndexOf(QChar('.'));
    const QString large = path.left(dot) + QStringLiteral("_m") + path.mid(dot);
    const QImage image(QFileInfo(large).isFile() ? large : path);
    return image.isNull() ? image
                          : image.scaled(kArtworkSize,
                                    kArtworkSize,
                                    Qt::KeepAspectRatioByExpanding,
                                    Qt::SmoothTransformation);
}

} // namespace

QImage mixxx::rekordbox::readPreview(const QString& anlzPath) {
    const QString base = anlzPath.left(anlzPath.length() - 3);
    for (const auto& extension : {QStringLiteral("2EX"),
                 QStringLiteral("EXT"),
                 QStringLiteral("DAT")}) {
        std::vector<Column> columns;
        try {
            if (readColumns(base + extension, &columns) > 0) {
                return draw(columns);
            }
        } catch (const std::exception& e) {
            qWarning() << "Cannot read the preview in" << base + extension << e.what();
        }
    }
    return {};
}

RekordboxPreviewDelegate::RekordboxPreviewDelegate(
        QTableView* pTableView, int analyzeColumn, int artworkColumn)
        : TableItemDelegate(pTableView),
          m_analyzeColumn(analyzeColumn),
          m_artworkColumn(artworkColumn),
          m_cache(kCachedTracks) {
    m_pool.setMaxThreadCount(1);
    m_pool.setThreadPriority(QThread::LowPriority);
    pTableView->viewport()->installEventFilter(this);
    if (auto* pTouchScroll = TouchScroll::of(pTableView)) {
        // Swiping over the waveforms scrolls, resting on one plays it
        pTouchScroll->setHoldArea([pSelf = QPointer<RekordboxPreviewDelegate>(this)](
                                          const QPoint& position) {
            return pSelf && pSelf->fractionAt(position) >= 0;
        });
    }
}

double RekordboxPreviewDelegate::fractionAt(const QPoint& position) const {
    const QModelIndex index = m_pTableView->indexAt(position);
    if (!index.isValid() || index.column() != m_analyzeColumn) {
        return -1;
    }
    const QRect rect = m_pTableView->visualRect(index);
    const double fraction = static_cast<double>(position.x() - rect.left()) /
            std::max(1, rect.width() - rect.height());
    return fraction < 1 ? fraction : -1;
}

RekordboxPreviewDelegate::~RekordboxPreviewDelegate() {
    m_pool.clear();
    m_pool.waitForDone();
}

const RekordboxPreviewDelegate::Entry* RekordboxPreviewDelegate::find(
        const QString& anlzPath, const QString& artworkPath) const {
    if (const Entry* pEntry = m_cache.object(anlzPath)) {
        return pEntry;
    }
    if (m_pending.contains(anlzPath)) {
        return nullptr;
    }
    // Rows that were scrolled past are not worth reading any more
    constexpr int kMaxPending = 24;
    if (m_pending.size() >= kMaxPending) {
        m_pool.clear();
        m_pending.clear();
    }
    m_pending.insert(anlzPath);
    auto* pThis = const_cast<RekordboxPreviewDelegate*>(this);
    m_pool.start([pThis, anlzPath, artworkPath] {
        const QImage waveform = mixxx::rekordbox::readPreview(anlzPath);
        const QImage artwork = readArtwork(artworkPath);
        // The destructor waits for this thread, and drops this call
        QMetaObject::invokeMethod(
                pThis,
                [pThis, anlzPath, waveform, artwork] {
                    pThis->m_pending.remove(anlzPath);
                    pThis->m_cache.insert(anlzPath,
                            new Entry{QPixmap::fromImage(waveform), QPixmap::fromImage(artwork)});
                    pThis->m_pTableView->viewport()->update();
                },
                Qt::QueuedConnection);
    });
    return nullptr;
}

void RekordboxPreviewDelegate::paintItem(QPainter* pPainter,
        const QStyleOptionViewItem& option,
        const QModelIndex& index) const {
    const QRect rect = option.rect.adjusted(0, 0, -1, -1);
    const int size = rect.height();
    pPainter->fillRect(rect, Qt::black);
    const QString anlzPath = index.siblingAtColumn(m_analyzeColumn).data().toString();
    const QString artworkPath = index.siblingAtColumn(m_artworkColumn).data().toString();
    const Entry* pEntry = anlzPath.isEmpty() ? nullptr : find(anlzPath, artworkPath);
    if (!pEntry) {
        return;
    }
    pPainter->setRenderHint(QPainter::SmoothPixmapTransform);
    if (!pEntry->waveform.isNull()) {
        pPainter->drawPixmap(rect.adjusted(2, 3, -size - 2, 0), pEntry->waveform);
    }
    if (!pEntry->artwork.isNull()) {
        pPainter->drawPixmap(
                QRect(rect.right() + 1 - size, rect.top(), size, size), pEntry->artwork);
    }
}

bool RekordboxPreviewDelegate::eventFilter(QObject* pObject, QEvent* pEvent) {
    if (pEvent->type() == QEvent::MouseButtonPress ||
            pEvent->type() == QEvent::MouseButtonDblClick) {
        const auto* pMouse = static_cast<QMouseEvent*>(pEvent);
        const QModelIndex index = m_pTableView->indexAt(pMouse->pos());
        const double fraction = fractionAt(pMouse->pos());
        if (pMouse->button() == Qt::LeftButton && fraction >= 0) {
            m_pressed = true;
            emit pressed(index, fraction);
            // Choose the row, but do not load it on a second touch
            m_pTableView->setCurrentIndex(index);
            return true;
        }
    } else if (m_pressed && pEvent->type() == QEvent::MouseMove) {
        return true;
    } else if (m_pressed &&
            (pEvent->type() == QEvent::MouseButtonRelease || pEvent->type() == QEvent::Hide)) {
        m_pressed = false;
        emit released();
        return pEvent->type() == QEvent::MouseButtonRelease;
    }
    return TableItemDelegate::eventFilter(pObject, pEvent);
}
