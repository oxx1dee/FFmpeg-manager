#pragma once

#include <QImage>
#include <QPixmap>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QWidget>

class QEvent;
class QFocusEvent;
class QKeyEvent;
class QMouseEvent;
class QPaintEvent;

namespace ui {

class CropEditor : public QWidget {
    Q_OBJECT

public:
    explicit CropEditor(QWidget* parent = nullptr);

    void setPreview(const QImage& image, const QSize& sourceSize);
    void setError(const QString& error);
    bool hasPreview() const;
    QSize sourceSize() const;
    QRect cropRect() const;
    QRectF displayedImageRect() const;
    void setCropRect(const QRect& rect);
    void resetCrop();
    void setAspectRatio(double ratio);
    double aspectRatio() const;

signals:
    void cropRectChanged(const QRect& rect);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    enum class Handle { None, TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left };
    enum class DragMode { None, Move, Resize, Draw };

    QRect fullCropRect() const;
    QRectF sourceRectToWidget(const QRect& source) const;
    QPointF sourceToWidget(const QPointF& source) const;
    QPoint widgetToCell(const QPointF& pos) const;
    Handle handleAt(const QPointF& pos) const;
    void applyDrag(const QPointF& pos);
    void updateHoverCursor(const QPointF& pos);
    void setHandleCursor(Handle handle);

    QPixmap m_pixmap;
    QSize m_sourceSize;
    bool m_hasPreview = false;
    QString m_errorText;
    QRect m_cropRect;
    double m_aspectRatio = 0.0;

    DragMode m_dragMode = DragMode::None;
    Handle m_dragHandle = Handle::None;
    QPointF m_dragStartPos;
    QRect m_dragStartRect;
    QPoint m_dragStartCell;
};

QImage loadCropPreviewImage(const QString& path, const QString& ffmpegPath, const QSize& expectedSize,
                            QString* error);

} // namespace ui
