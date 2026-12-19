#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QFrame>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QWidget>
#include <algorithm>

namespace a2d::ui {

// Crisp custom pill toggle switch (zero external assets, event-driven paint).
class ToggleSwitch final : public QAbstractButton {
    Q_OBJECT
public:
    explicit ToggleSwitch(QWidget* parent = nullptr) : QAbstractButton(parent) {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(38, 22);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF track(1, 1, width() - 2, height() - 2);
        const bool on = isChecked();
        const bool en = isEnabled();

        QColor bg = on ? QColor("#22C55E") : QColor("#272B35");
        if (!en) {
            bg = on ? QColor("#1C452C") : QColor("#1B1E25");
        }
        p.setPen(QPen(on ? bg.lighter(115) : QColor("#353B48"), 1.0));
        p.setBrush(bg);
        p.drawRoundedRect(track, 10.0, 10.0);

        const qreal knobD = 14.0;
        const qreal knobX = on ? (width() - knobD - 4.0) : 4.0;
        QColor knob = en ? (on ? QColor("#FFFFFF") : QColor("#7E8696")) : QColor("#545B69");
        p.setPen(Qt::NoPen);
        p.setBrush(knob);
        p.drawEllipse(QRectF(knobX, 4.0, knobD, knobD));
    }
};

// Minimal crisp status dot with optional subtle halo when running.
class StatusDot final : public QWidget {
    Q_OBJECT
public:
    explicit StatusDot(const QColor& color = QColor("#5A6270"), bool glow = false, QWidget* parent = nullptr)
        : QWidget(parent), color_(color), glow_(glow) {
        setFixedSize(12, 12);
    }

    void setStateColor(const QColor& color, bool glow) {
        color_ = color;
        glow_ = glow;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        if (glow_) {
            QColor halo = color_;
            halo.setAlpha(60);
            p.setPen(Qt::NoPen);
            p.setBrush(halo);
            p.drawEllipse(QRectF(1, 1, 10, 10));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(color_);
        p.drawEllipse(QRectF(3, 3, 6, 6));
    }

private:
    QColor color_;
    bool glow_;
};

// High-craft miniature phone/tablet silhouette for Virtual Device rows.
class DeviceThumbnail final : public QWidget {
    Q_OBJECT
public:
    DeviceThumbnail(bool isTablet, bool active, bool running, QWidget* parent = nullptr)
        : QWidget(parent), tablet_(isTablet), active_(active), running_(running) {
        setFixedSize(54, 62);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const qreal w = tablet_ ? 46.0 : 28.0;
        const qreal h = tablet_ ? 34.0 : 52.0;
        const qreal x = (width() - w) / 2.0;
        const qreal y = (height() - h) / 2.0;
        const qreal r = tablet_ ? 5.0 : 6.0;

        // Subtle soft ground shadow
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 95));
        p.drawRoundedRect(QRectF(x + 1.0, y + 3.0, w, h), r, r);

        // Outer metallic chamfer frame
        QLinearGradient frameGrad(x, y, x + w, y + h);
        if (active_) {
            frameGrad.setColorAt(0.0, QColor("#565E70"));
            frameGrad.setColorAt(1.0, QColor("#2D323E"));
        } else {
            frameGrad.setColorAt(0.0, QColor("#3A3F4B"));
            frameGrad.setColorAt(1.0, QColor("#22252E"));
        }
        p.setBrush(frameGrad);
        p.setPen(QPen(active_ ? QColor("#6C768C") : QColor("#333845"), 1.0));
        p.drawRoundedRect(QRectF(x, y, w, h), r, r);

        // Side hardware button notch
        if (!tablet_) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#4B5263"));
            p.drawRect(QRectF(x + w, y + 13.0, 1.8, 7.0));
            p.drawRect(QRectF(x + w, y + 23.0, 1.8, 10.0));
        }

        // Inner screen glass with restrained obsidian/studio gradient
        const QRectF scr(x + 2.5, y + 2.5, w - 5.0, h - 5.0);
        QLinearGradient screenGrad(scr.topLeft(), scr.bottomRight());
        if (running_) {
            screenGrad.setColorAt(0.0, QColor("#122B22"));
            screenGrad.setColorAt(1.0, QColor("#0C1814"));
        } else if (active_) {
            screenGrad.setColorAt(0.0, QColor("#1D2433"));
            screenGrad.setColorAt(1.0, QColor("#11141C"));
        } else {
            screenGrad.setColorAt(0.0, QColor("#181B22"));
            screenGrad.setColorAt(1.0, QColor("#0E1015"));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(screenGrad);
        p.drawRoundedRect(scr, r - 2.0, r - 2.0);

        // Camera punch-hole / dot
        p.setBrush(QColor("#090B0E"));
        if (tablet_) {
            p.drawEllipse(QPointF(scr.center().x(), scr.top() + 2.8), 1.1, 1.1);
        } else {
            p.drawEllipse(QPointF(scr.center().x(), scr.top() + 3.4), 1.5, 1.5);
            // Tiny bottom gesture indicator bar
            p.setBrush(active_ ? QColor(235, 240, 248, 120) : QColor(150, 160, 175, 55));
            p.drawRoundedRect(QRectF(scr.center().x() - 5.0, scr.bottom() - 3.2, 10.0, 1.4), 0.7, 0.7);
        }

        // Active emerald indicator dot if running
        if (running_) {
            p.setBrush(QColor("#22C55E"));
            p.drawEllipse(QPointF(scr.center().x(), scr.center().y()), 2.6, 2.6);
        }
    }

private:
    bool tablet_;
    bool active_;
    bool running_;
};

// Studio dot-grid canvas behind the Emulator hardware chassis.
class StudioBackdrop final : public QFrame {
    Q_OBJECT
public:
    explicit StudioBackdrop(QWidget* parent = nullptr) : QFrame(parent) {}

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);

        // Deep matte studio ground with ultra-subtle radial lift behind the device
        p.fillRect(rect(), QColor("#0E1014"));

        QRadialGradient lift(rect().center(), std::max(width(), height()) * 0.55);
        lift.setColorAt(0.0, QColor(36, 41, 52, 85));
        lift.setColorAt(1.0, QColor(14, 16, 20, 0));
        p.fillRect(rect(), lift);

        // Precision 24px studio dot grid (low contrast, zero visual noise)
        p.setPen(QColor(255, 255, 255, 13));
        for (int y = 16; y < height(); y += 24) {
            for (int x = 16; x < width(); x += 24) {
                p.drawPoint(x, y);
            }
        }
    }
};

// Hardware-modeled device bezel chassis for the Emulator Workspace.
class DeviceChassis final : public QFrame {
    Q_OBJECT
public:
    explicit DeviceChassis(QWidget* parent = nullptr) : QFrame(parent) {
        setAttribute(Qt::WA_TranslucentBackground, true);
    }

    void setLandscape(bool land) {
        landscape_ = land;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF body = rect().adjusted(4, 4, -4, -4);
        const qreal radius = 28.0;

        // Soft ambient drop shadow
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 120));
        p.drawRoundedRect(body.translated(0, 4), radius, radius);

        // Outer machined frame gradient
        QLinearGradient rim(body.topLeft(), body.bottomRight());
        rim.setColorAt(0.0, QColor("#3B4150"));
        rim.setColorAt(0.4, QColor("#1F232C"));
        rim.setColorAt(1.0, QColor("#2D323E"));
        p.setBrush(rim);
        p.setPen(QPen(QColor("#485063"), 1.0));
        p.drawRoundedRect(body, radius, radius);

        // Inner dark bezel face
        const QRectF bezel = body.adjusted(2.5, 2.5, -2.5, -2.5);
        p.setBrush(QColor("#090B0E"));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(bezel, radius - 2.0, radius - 2.0);

        // Side hardware buttons (volume + power)
        p.setBrush(QColor("#3D4454"));
        if (!landscape_) {
            p.drawRoundedRect(QRectF(body.right() - 0.5, body.top() + 82, 3.5, 36), 1.5, 1.5);
            p.drawRoundedRect(QRectF(body.right() - 0.5, body.top() + 132, 3.5, 62), 1.5, 1.5);
        } else {
            p.drawRoundedRect(QRectF(body.left() + 82, body.top() - 3.0, 36, 3.5), 1.5, 1.5);
            p.drawRoundedRect(QRectF(body.left() + 132, body.top() - 3.0, 62, 3.5), 1.5, 1.5);
        }

        // Camera punch-hole
        p.setBrush(QColor("#171A21"));
        p.setPen(QPen(QColor("#282D39"), 1.0));
        if (!landscape_) {
            p.drawEllipse(QPointF(body.center().x(), body.top() + 16.0), 4.2, 4.2);
        } else {
            p.drawEllipse(QPointF(body.left() + 16.0, body.center().y()), 4.2, 4.2);
        }
    }

private:
    bool landscape_ = false;
};

// Clickable subtle hairline row card for Device Manager.
class DeviceRowFrame final : public QFrame {
    Q_OBJECT
public:
    explicit DeviceRowFrame(bool selected, QWidget* parent = nullptr)
        : QFrame(parent), selected_(selected) {
        setAttribute(Qt::WA_Hover, true);
        setCursor(Qt::PointingHandCursor);
        setObjectName(selected ? "DeviceRowSelected" : "DeviceRow");
    }

signals:
    void clicked();

protected:
    void mousePressEvent(QMouseEvent* event) override {
        emit clicked();
        QFrame::mousePressEvent(event);
    }

private:
    bool selected_;
};

} // namespace a2d::ui
