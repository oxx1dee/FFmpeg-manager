#include "ui/CropEditor.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QFocusEvent>
#include <QImageReader>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QStyle>
#include <QStyleOption>

#include <cmath>

namespace ui {

namespace {

constexpr int kMargin = 12;
constexpr int kMaxCrop = 16384;
constexpr int kPreviewMaxSide = 1600;
constexpr double kHandleSize = 8.0;
constexpr double kHandleHitRadius = 10.0;

QSize fitSizeIn(int maxWidth, int maxHeight, double ratio)
{
    maxWidth = qMax(1, maxWidth);
    maxHeight = qMax(1, maxHeight);
    int width = maxWidth;
    int height = maxHeight;
    if (double(maxWidth) / double(maxHeight) > ratio) {
        height = maxHeight;
        width = qRound(double(height) * ratio);
    } else {
        width = maxWidth;
        height = qRound(double(width) / ratio);
    }
    return {qBound(1, width, maxWidth), qBound(1, height, maxHeight)};
}

QSize boundedPreviewSize(const QSize& size)
{
    if (size.width() <= kPreviewMaxSide && size.height() <= kPreviewMaxSide)
        return size;
    if (size.width() >= size.height()) {
        const int height = qMax(1, qRound(double(size.height()) * kPreviewMaxSide / double(size.width())));
        return {kPreviewMaxSide, height};
    }
    const int width = qMax(1, qRound(double(size.width()) * kPreviewMaxSide / double(size.height())));
    return {width, kPreviewMaxSide};
}

} // namespace

CropEditor::CropEditor(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("cropEditor"));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumHeight(280);
    setMaximumHeight(320);
    setAccessibleName(QStringLiteral("Область обрезки изображения"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void CropEditor::setPreview(const QImage& image, const QSize& sourceSize)
{
    if (image.isNull() || sourceSize.width() <= 0 || sourceSize.height() <= 0) {
        setError(QStringLiteral("Не удалось загрузить превью изображения."));
        return;
    }
    m_pixmap = QPixmap::fromImage(image);
    m_sourceSize = sourceSize;
    m_hasPreview = true;
    m_errorText.clear();
    m_aspectRatio = 0.0;
    m_dragMode = DragMode::None;
    m_dragHandle = Handle::None;
    const QRect full = fullCropRect();
    const bool changed = m_cropRect != full;
    m_cropRect = full;
    update();
    if (changed)
        emit cropRectChanged(m_cropRect);
}

void CropEditor::setError(const QString& error)
{
    m_pixmap = QPixmap();
    m_sourceSize = QSize();
    m_hasPreview = false;
    m_errorText = error.isEmpty() ? QStringLiteral("Превью недоступно.") : error;
    m_aspectRatio = 0.0;
    m_dragMode = DragMode::None;
    m_dragHandle = Handle::None;
    const bool hadRect = !m_cropRect.isEmpty();
    m_cropRect = QRect();
    unsetCursor();
    update();
    if (hadRect)
        emit cropRectChanged(m_cropRect);
}

bool CropEditor::hasPreview() const
{
    return m_hasPreview && !m_pixmap.isNull();
}

QSize CropEditor::sourceSize() const
{
    return m_sourceSize;
}

QRect CropEditor::cropRect() const
{
    return m_cropRect;
}

double CropEditor::aspectRatio() const
{
    return m_aspectRatio;
}

QRect CropEditor::fullCropRect() const
{
    if (m_sourceSize.width() <= 0 || m_sourceSize.height() <= 0)
        return {};
    return QRect(0, 0, qMin(m_sourceSize.width(), kMaxCrop), qMin(m_sourceSize.height(), kMaxCrop));
}

QRectF CropEditor::displayedImageRect() const
{
    if (!hasPreview())
        return {};
    const QRectF available = QRectF(rect()).adjusted(kMargin, kMargin, -kMargin, -kMargin);
    if (available.width() <= 0.0 || available.height() <= 0.0)
        return {};
    const double sourceRatio = double(m_sourceSize.width()) / double(m_sourceSize.height());
    double width = available.width();
    double height = available.height();
    if (width / height > sourceRatio)
        width = height * sourceRatio;
    else
        height = width / sourceRatio;
    return {available.left() + (available.width() - width) / 2.0,
            available.top() + (available.height() - height) / 2.0, width, height};
}

void CropEditor::setCropRect(const QRect& rect)
{
    if (!hasPreview())
        return;
    const QRect input = rect.normalized();
    const int width = qBound(1, input.width(), qMin(m_sourceSize.width(), kMaxCrop));
    const int height = qBound(1, input.height(), qMin(m_sourceSize.height(), kMaxCrop));
    const int maxX = qMin(m_sourceSize.width() - width, kMaxCrop);
    const int maxY = qMin(m_sourceSize.height() - height, kMaxCrop);
    const QRect normalized(qBound(0, input.x(), maxX), qBound(0, input.y(), maxY), width, height);
    if (normalized == m_cropRect)
        return;
    m_cropRect = normalized;
    update();
    emit cropRectChanged(m_cropRect);
}

void CropEditor::resetCrop()
{
    if (!hasPreview())
        return;
    m_aspectRatio = 0.0;
    const QRect full = fullCropRect();
    if (full == m_cropRect) {
        update();
        return;
    }
    m_cropRect = full;
    update();
    emit cropRectChanged(m_cropRect);
}

void CropEditor::setAspectRatio(double ratio)
{
    if (!std::isfinite(ratio) || ratio <= 0.0) {
        m_aspectRatio = 0.0;
        update();
        return;
    }
    m_aspectRatio = ratio;
    if (!hasPreview())
        return;
    const QSize fitted = fitSizeIn(m_cropRect.width(), m_cropRect.height(), ratio);
    const QRect current = m_cropRect;
    const int x = current.x() + (current.width() - fitted.width()) / 2;
    const int y = current.y() + (current.height() - fitted.height()) / 2;
    setCropRect(QRect(x, y, fitted.width(), fitted.height()));
    update();
}

QPointF CropEditor::sourceToWidget(const QPointF& source) const
{
    const QRectF image = displayedImageRect();
    if (image.isEmpty() || m_sourceSize.width() <= 0 || m_sourceSize.height() <= 0)
        return {};
    return {image.left() + source.x() / double(m_sourceSize.width()) * image.width(),
            image.top() + source.y() / double(m_sourceSize.height()) * image.height()};
}

QRectF CropEditor::sourceRectToWidget(const QRect& source) const
{
    const QPointF topLeft = sourceToWidget(QPointF(source.x(), source.y()));
    const QPointF bottomRight =
        sourceToWidget(QPointF(source.x() + source.width(), source.y() + source.height()));
    return QRectF(topLeft, bottomRight);
}

QPoint CropEditor::widgetToCell(const QPointF& pos) const
{
    const QRectF image = displayedImageRect();
    if (image.isEmpty() || m_sourceSize.width() <= 0 || m_sourceSize.height() <= 0)
        return {};
    const double sourceX = (pos.x() - image.left()) / image.width() * double(m_sourceSize.width());
    const double sourceY = (pos.y() - image.top()) / image.height() * double(m_sourceSize.height());
    const int x = qBound(0, int(std::floor(sourceX)), m_sourceSize.width() - 1);
    const int y = qBound(0, int(std::floor(sourceY)), m_sourceSize.height() - 1);
    return {x, y};
}

CropEditor::Handle CropEditor::handleAt(const QPointF& pos) const
{
    if (!hasPreview() || m_cropRect.isEmpty())
        return Handle::None;
    const double x = m_cropRect.x();
    const double y = m_cropRect.y();
    const double width = m_cropRect.width();
    const double height = m_cropRect.height();
    const struct {
        Handle handle;
        QPointF point;
    } candidates[] = {
        {Handle::TopLeft, sourceToWidget({x, y})},
        {Handle::Top, sourceToWidget({x + width / 2.0, y})},
        {Handle::TopRight, sourceToWidget({x + width, y})},
        {Handle::Right, sourceToWidget({x + width, y + height / 2.0})},
        {Handle::BottomRight, sourceToWidget({x + width, y + height})},
        {Handle::Bottom, sourceToWidget({x + width / 2.0, y + height})},
        {Handle::BottomLeft, sourceToWidget({x, y + height})},
        {Handle::Left, sourceToWidget({x, y + height / 2.0})},
    };
    Handle best = Handle::None;
    double bestDistance = kHandleHitRadius;
    for (const auto& candidate : candidates) {
        const double distance = std::hypot(candidate.point.x() - pos.x(), candidate.point.y() - pos.y());
        if (distance <= bestDistance) {
            bestDistance = distance;
            best = candidate.handle;
        }
    }
    return best;
}

void CropEditor::setHandleCursor(Handle handle)
{
    switch (handle) {
    case Handle::TopLeft:
    case Handle::BottomRight:
        setCursor(Qt::SizeFDiagCursor);
        break;
    case Handle::TopRight:
    case Handle::BottomLeft:
        setCursor(Qt::SizeBDiagCursor);
        break;
    case Handle::Left:
    case Handle::Right:
        setCursor(Qt::SizeHorCursor);
        break;
    case Handle::Top:
    case Handle::Bottom:
        setCursor(Qt::SizeVerCursor);
        break;
    case Handle::None:
        unsetCursor();
        break;
    }
}

void CropEditor::updateHoverCursor(const QPointF& pos)
{
    if (!hasPreview() || !isEnabled()) {
        unsetCursor();
        return;
    }
    const Handle handle = handleAt(pos);
    if (handle != Handle::None) {
        setHandleCursor(handle);
        return;
    }
    if (sourceRectToWidget(m_cropRect).contains(pos)) {
        setCursor(Qt::SizeAllCursor);
        return;
    }
    if (displayedImageRect().contains(pos)) {
        setCursor(Qt::CrossCursor);
        return;
    }
    unsetCursor();
}

void CropEditor::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);
    if (!hasPreview() || m_cropRect.isEmpty() || displayedImageRect().isEmpty()) {
        event->accept();
        return;
    }
    const QPointF pos = event->position();
    m_dragStartPos = pos;
    m_dragStartRect = m_cropRect;
    m_dragMode = DragMode::None;
    m_dragHandle = Handle::None;
    const Handle handle = handleAt(pos);
    if (handle != Handle::None) {
        m_dragMode = DragMode::Resize;
        m_dragHandle = handle;
    } else if (sourceRectToWidget(m_cropRect).contains(pos)) {
        m_dragMode = DragMode::Move;
    } else if (displayedImageRect().contains(pos)) {
        m_dragMode = DragMode::Draw;
        m_dragStartCell = widgetToCell(pos);
    }
    event->accept();
}

void CropEditor::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragMode != DragMode::None) {
        applyDrag(event->position());
        event->accept();
        return;
    }
    updateHoverCursor(event->position());
    QWidget::mouseMoveEvent(event);
}

void CropEditor::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        if (m_dragMode != DragMode::None) {
            if (event->position() != m_dragStartPos)
                applyDrag(event->position());
            m_dragMode = DragMode::None;
            m_dragHandle = Handle::None;
            updateHoverCursor(event->position());
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void CropEditor::applyDrag(const QPointF& pos)
{
    if (!hasPreview())
        return;
    const QRectF image = displayedImageRect();
    if (image.isEmpty())
        return;
    const int sourceWidth = m_sourceSize.width();
    const int sourceHeight = m_sourceSize.height();
    const int maxWidth = qMin(sourceWidth, kMaxCrop);
    const int maxHeight = qMin(sourceHeight, kMaxCrop);
    const double scaleX = image.width() / double(sourceWidth);
    const double scaleY = image.height() / double(sourceHeight);
    const QRect start = m_dragStartRect;

    if (m_dragMode == DragMode::Move) {
        const int dx = qRound((pos.x() - m_dragStartPos.x()) / scaleX);
        const int dy = qRound((pos.y() - m_dragStartPos.y()) / scaleY);
        setCropRect(start.translated(dx, dy));
        return;
    }

    if (m_dragMode == DragMode::Draw) {
        const QPoint cell = widgetToCell(pos);
        const int left = qMin(m_dragStartCell.x(), cell.x());
        const int right = qMax(m_dragStartCell.x(), cell.x()) + 1;
        const int top = qMin(m_dragStartCell.y(), cell.y());
        const int bottom = qMax(m_dragStartCell.y(), cell.y()) + 1;
        const int rawWidth = right - left;
        const int rawHeight = bottom - top;
        if (m_aspectRatio > 0.0) {
            const QSize fitted = fitSizeIn(rawWidth, rawHeight, m_aspectRatio);
            const bool rightward = cell.x() >= m_dragStartCell.x();
            const bool downward = cell.y() >= m_dragStartCell.y();
            const int x = rightward ? m_dragStartCell.x() : m_dragStartCell.x() + 1 - fitted.width();
            const int y = downward ? m_dragStartCell.y() : m_dragStartCell.y() + 1 - fitted.height();
            setCropRect(QRect(x, y, fitted.width(), fitted.height()));
        } else {
            setCropRect(QRect(left, top, rawWidth, rawHeight));
        }
        return;
    }

    if (m_dragMode != DragMode::Resize)
        return;

    const int dx = qRound((pos.x() - m_dragStartPos.x()) / scaleX);
    const int dy = qRound((pos.y() - m_dragStartPos.y()) / scaleY);
    const int x0 = start.x();
    const int y0 = start.y();
    const int x1 = start.x() + start.width();
    const int y1 = start.y() + start.height();
    const bool left = m_dragHandle == Handle::TopLeft || m_dragHandle == Handle::Left
        || m_dragHandle == Handle::BottomLeft;
    const bool right = m_dragHandle == Handle::TopRight || m_dragHandle == Handle::Right
        || m_dragHandle == Handle::BottomRight;
    const bool top = m_dragHandle == Handle::TopLeft || m_dragHandle == Handle::Top
        || m_dragHandle == Handle::TopRight;
    const bool bottom = m_dragHandle == Handle::BottomLeft || m_dragHandle == Handle::Bottom
        || m_dragHandle == Handle::BottomRight;

    if (m_aspectRatio <= 0.0) {
        int nx0 = x0;
        int nx1 = x1;
        int ny0 = y0;
        int ny1 = y1;
        if (left) {
            const int minX0 = qMax(0, x1 - maxWidth);
            const int maxX0 = qMax(minX0, qMin(x1 - 1, kMaxCrop));
            nx0 = qBound(minX0, x0 + dx, maxX0);
        } else if (right) {
            const int minX1 = x0 + 1;
            const int maxX1 = qMax(minX1, qMin(sourceWidth, x0 + maxWidth));
            nx1 = qBound(minX1, x1 + dx, maxX1);
        }
        if (top) {
            const int minY0 = qMax(0, y1 - maxHeight);
            const int maxY0 = qMax(minY0, qMin(y1 - 1, kMaxCrop));
            ny0 = qBound(minY0, y0 + dy, maxY0);
        } else if (bottom) {
            const int minY1 = y0 + 1;
            const int maxY1 = qMax(minY1, qMin(sourceHeight, y0 + maxHeight));
            ny1 = qBound(minY1, y1 + dy, maxY1);
        }
        setCropRect(QRect(nx0, ny0, nx1 - nx0, ny1 - ny0));
        return;
    }

    if ((left || right) && (top || bottom)) {
        int maxWidthAvailable = 1;
        int maxHeightAvailable = 1;
        int desiredWidth = 1;
        int desiredHeight = 1;
        if (right) {
            maxWidthAvailable = qMin(sourceWidth - x0, maxWidth);
            desiredWidth = qBound(1, start.width() + dx, qMax(1, maxWidthAvailable));
        } else {
            maxWidthAvailable = qMin(x1, maxWidth);
            desiredWidth = qBound(1, start.width() - dx, qMax(1, maxWidthAvailable));
        }
        if (bottom) {
            maxHeightAvailable = qMin(sourceHeight - y0, maxHeight);
            desiredHeight = qBound(1, start.height() + dy, qMax(1, maxHeightAvailable));
        } else {
            maxHeightAvailable = qMin(y1, maxHeight);
            desiredHeight = qBound(1, start.height() - dy, qMax(1, maxHeightAvailable));
        }
        const QSize fitted = fitSizeIn(desiredWidth, desiredHeight, m_aspectRatio);
        const int nx = right ? x0 : x1 - fitted.width();
        const int ny = bottom ? y0 : y1 - fitted.height();
        setCropRect(QRect(nx, ny, fitted.width(), fitted.height()));
        return;
    }

    const int centerX = x0 + start.width() / 2;
    const int centerY = y0 + start.height() / 2;
    if (left || right) {
        int maxWidthAvailable = 1;
        int desiredWidth = 1;
        if (right) {
            maxWidthAvailable = qMin(sourceWidth - x0, maxWidth);
            desiredWidth = qBound(1, start.width() + dx, qMax(1, maxWidthAvailable));
        } else {
            maxWidthAvailable = qMin(x1, maxWidth);
            desiredWidth = qBound(1, start.width() - dx, qMax(1, maxWidthAvailable));
        }
        const QSize fitted = fitSizeIn(desiredWidth, maxHeight, m_aspectRatio);
        const int nx = right ? x0 : x1 - fitted.width();
        const int ny = qRound(double(centerY) - fitted.height() / 2.0);
        setCropRect(QRect(nx, ny, fitted.width(), fitted.height()));
        return;
    }
    if (top || bottom) {
        int maxHeightAvailable = 1;
        int desiredHeight = 1;
        if (bottom) {
            maxHeightAvailable = qMin(sourceHeight - y0, maxHeight);
            desiredHeight = qBound(1, start.height() + dy, qMax(1, maxHeightAvailable));
        } else {
            maxHeightAvailable = qMin(y1, maxHeight);
            desiredHeight = qBound(1, start.height() - dy, qMax(1, maxHeightAvailable));
        }
        const QSize fitted = fitSizeIn(maxWidth, desiredHeight, m_aspectRatio);
        const int nx = qRound(double(centerX) - fitted.width() / 2.0);
        const int ny = bottom ? y0 : y1 - fitted.height();
        setCropRect(QRect(nx, ny, fitted.width(), fitted.height()));
    }
}

void CropEditor::keyPressEvent(QKeyEvent* event)
{
    if (!hasPreview() || m_cropRect.isEmpty()) {
        QWidget::keyPressEvent(event);
        return;
    }
    int dx = 0;
    int dy = 0;
    switch (event->key()) {
    case Qt::Key_Left:
        dx = -1;
        break;
    case Qt::Key_Right:
        dx = 1;
        break;
    case Qt::Key_Up:
        dy = -1;
        break;
    case Qt::Key_Down:
        dy = 1;
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
    if (modifiers == Qt::NoModifier) {
        setCropRect(m_cropRect.translated(dx, dy));
        event->accept();
        return;
    }
    if (modifiers != Qt::ShiftModifier) {
        QWidget::keyPressEvent(event);
        return;
    }
    const int maxWidth = qMax(1, qMin(m_sourceSize.width() - m_cropRect.x(), kMaxCrop));
    const int maxHeight = qMax(1, qMin(m_sourceSize.height() - m_cropRect.y(), kMaxCrop));
    int width = m_cropRect.width();
    int height = m_cropRect.height();
    if (dx != 0) {
        width = qBound(1, width + dx, maxWidth);
        if (m_aspectRatio > 0.0) {
            const QSize fitted = fitSizeIn(width, maxHeight, m_aspectRatio);
            width = fitted.width();
            height = fitted.height();
        } else {
            height = qBound(1, height, maxHeight);
        }
    } else {
        height = qBound(1, height + dy, maxHeight);
        if (m_aspectRatio > 0.0) {
            const QSize fitted = fitSizeIn(maxWidth, height, m_aspectRatio);
            width = fitted.width();
            height = fitted.height();
        } else {
            width = qBound(1, width, maxWidth);
        }
    }
    setCropRect(QRect(m_cropRect.x(), m_cropRect.y(), width, height));
    event->accept();
}

void CropEditor::focusInEvent(QFocusEvent* event)
{
    QWidget::focusInEvent(event);
    update();
}

void CropEditor::focusOutEvent(QFocusEvent* event)
{
    QWidget::focusOutEvent(event);
    update();
}

void CropEditor::leaveEvent(QEvent* event)
{
    if (m_dragMode == DragMode::None)
        unsetCursor();
    QWidget::leaveEvent(event);
}

void CropEditor::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    QStyleOption option;
    option.initFrom(this);
    style()->drawPrimitive(QStyle::PE_Widget, &option, &painter, this);

    if (!hasPreview()) {
        if (!m_errorText.isEmpty()) {
            painter.setPen(isEnabled() ? palette().color(QPalette::BrightText)
                                       : palette().color(QPalette::Disabled, QPalette::WindowText));
            painter.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap,
                             m_errorText);
        }
        return;
    }

    const QRectF image = displayedImageRect();
    if (image.isEmpty())
        return;

    if (!isEnabled())
        painter.setOpacity(0.65);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawPixmap(image, m_pixmap, QRectF(m_pixmap.rect()));

    const QRectF crop = sourceRectToWidget(m_cropRect);
    QPainterPath overlay;
    overlay.setFillRule(Qt::OddEvenFill);
    overlay.addRect(image);
    overlay.addRect(crop);
    painter.fillPath(overlay, QColor(0, 0, 0, 140));

    painter.save();
    painter.setClipRect(crop);
    QPen gridPen(QColor(255, 255, 255, 150), 1.0);
    gridPen.setCosmetic(true);
    painter.setPen(gridPen);
    for (int i = 1; i <= 2; ++i) {
        const double x = crop.left() + crop.width() * i / 3.0;
        const double y = crop.top() + crop.height() * i / 3.0;
        painter.drawLine(QPointF(x, crop.top()), QPointF(x, crop.bottom()));
        painter.drawLine(QPointF(crop.left(), y), QPointF(crop.right(), y));
    }
    painter.restore();

    const QColor accent = palette().color(QPalette::Highlight);
    QPen borderPen(accent, 2.0);
    borderPen.setCosmetic(true);
    painter.setPen(borderPen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(crop);

    const double xs[3] = {crop.left(), crop.center().x(), crop.right()};
    const double ys[3] = {crop.top(), crop.center().y(), crop.bottom()};
    QPen handlePen(Qt::white, 1.0);
    handlePen.setCosmetic(true);
    painter.setPen(handlePen);
    painter.setBrush(accent);
    const double half = kHandleSize / 2.0;
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            if (row == 1 && column == 1)
                continue;
            painter.drawRect(QRectF(xs[column] - half, ys[row] - half, kHandleSize, kHandleSize));
        }
    }
}

QImage loadCropPreviewImage(const QString& path, const QString& ffmpegPath, const QSize& expectedSize,
                            QString* error)
{
    // shortcut: sync preview decode on UI thread, move to worker if large files cause noticeable stalls.
    const auto fail = [error](const QString& message) {
        if (error)
            *error = message;
        return QImage();
    };
    if (error)
        error->clear();
    if (expectedSize.width() <= 0 || expectedSize.height() <= 0)
        return fail(QStringLiteral("Не удалось определить размеры изображения для превью."));
    if (path.isEmpty() || !QFileInfo::exists(path))
        return fail(QStringLiteral("Файл превью не найден: %1").arg(path));

    const QSize scaledSize = boundedPreviewSize(expectedSize);
    {
        QImageReader reader(path);
        reader.setAutoTransform(false);
        if (reader.size() == expectedSize) {
            if (scaledSize != reader.size())
                reader.setScaledSize(scaledSize);
            const QImage image = reader.read();
            if (!image.isNull() && image.size() == scaledSize)
                return image;
        }
    }

    if (ffmpegPath.isEmpty())
        return fail(QStringLiteral("Не удалось прочитать превью: ffmpeg не найден."));
    QProcess process;
    process.setProgram(ffmpegPath);
    process.setArguments({QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-nostdin"),
                          QStringLiteral("-i"), path, QStringLiteral("-frames:v"), QStringLiteral("1"),
                          QStringLiteral("-f"), QStringLiteral("image2pipe"), QStringLiteral("-vcodec"),
                          QStringLiteral("png"), QStringLiteral("-")});
    process.start();
    if (!process.waitForStarted(5000)) {
        process.kill();
        process.waitForFinished(2000);
        return fail(QStringLiteral("Не удалось запустить ffmpeg для загрузки превью: %1")
                        .arg(process.errorString()));
    }

    QByteArray output;
    QByteArray diagnostics;
    QElapsedTimer timer;
    timer.start();
    bool timedOut = false;
    while (true) {
        process.waitForReadyRead(50);
        output += process.readAllStandardOutput();
        diagnostics += process.readAllStandardError();
        if (process.state() == QProcess::NotRunning) {
            output += process.readAllStandardOutput();
            diagnostics += process.readAllStandardError();
            break;
        }
        if (timer.elapsed() > 10000) {
            timedOut = true;
            process.kill();
            process.waitForFinished(2000);
            output += process.readAllStandardOutput();
            diagnostics += process.readAllStandardError();
            break;
        }
    }
    if (timedOut)
        return fail(QStringLiteral("Истекло время ожидания загрузки превью через ffmpeg."));
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString detail = QString::fromLocal8Bit(diagnostics).trimmed();
        if (detail.size() > 200)
            detail = detail.left(200);
        return fail(detail.isEmpty()
                        ? QStringLiteral("ffmpeg не смог прочитать изображение для превью.")
                        : QStringLiteral("ffmpeg не смог прочитать изображение для превью: %1").arg(detail));
    }

    QImage image = QImage::fromData(output, "PNG");
    if (image.isNull())
        return fail(QStringLiteral("ffmpeg вернул некорректный кадр превью."));
    if (image.size() != expectedSize) {
        return fail(QStringLiteral("Размер превью (%1×%2 px) не совпадает с размерами изображения (%3×%4 px).")
                        .arg(image.width())
                        .arg(image.height())
                        .arg(expectedSize.width())
                        .arg(expectedSize.height()));
    }
    if (image.size() != scaledSize) {
        image = image.scaled(scaledSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}

} // namespace ui
