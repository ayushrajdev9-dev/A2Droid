#pragma once

#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QtMath>

namespace a2d::ui::icons {

enum class Kind {
    Logo,
    Devices,
    Emulator,
    Runtime,
    Performance,
    Settings,
    Diagnostics,
    Play,
    Stop,
    Restart,
    Plus,
    Trash,
    Clone,
    Search,
    Refresh,
    Export,
    Folder,
    Gps,
    Battery,
    Network,
    Camera,
    Sensors,
    Apps,
    Files,
    Snapshot,
    Rotate,
    VolUp,
    VolDown,
    Back,
    Home,
    Recents,
    Power,
    Phone,
    Tablet,
    Check,
    Warn
};

inline QIcon make(Kind kind, const QColor& color = QColor("#C6CEDB"), int size = 18) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = static_cast<qreal>(size);
    const qreal u = s / 20.0;
    QPen pen(color, std::max(1.25, 1.55 * u), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    auto pt = [u](qreal x, qreal y) { return QPointF(x * u, y * u); };
    auto rect = [u](qreal x, qreal y, qreal w, qreal h) { return QRectF(x * u, y * u, w * u, h * u); };

    switch (kind) {
    case Kind::Logo: {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#E12D63"));
        p.drawRoundedRect(rect(1.5, 1.5, 17, 17), 5.0 * u, 5.0 * u);
        p.setPen(QPen(QColor("#FFFFFF"), 1.9 * u, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawLine(pt(6, 14), pt(10, 5.5));
        p.drawLine(pt(10, 5.5), pt(14, 14));
        p.drawLine(pt(7.4, 11.4), pt(12.6, 11.4));
        break;
    }
    case Kind::Devices:
        p.drawRoundedRect(rect(2.5, 3.5, 10, 13), 2 * u, 2 * u);
        p.drawLine(pt(6.2, 14), pt(8.8, 14));
        p.drawRoundedRect(rect(10.5, 6.5, 7, 10), 1.5 * u, 1.5 * u);
        break;
    case Kind::Emulator:
        p.drawRoundedRect(rect(5.5, 2, 9, 16), 2.2 * u, 2.2 * u);
        p.drawLine(pt(8.5, 4.3), pt(11.5, 4.3));
        p.drawLine(pt(8.8, 15.6), pt(11.2, 15.6));
        break;
    case Kind::Runtime:
        p.drawRoundedRect(rect(5, 5, 10, 10), 1.8 * u, 1.8 * u);
        p.drawRect(rect(8, 8, 4, 4));
        for (qreal v : {7.5, 12.5}) {
            p.drawLine(pt(v, 2.5), pt(v, 5));
            p.drawLine(pt(v, 15), pt(v, 17.5));
            p.drawLine(pt(2.5, v), pt(5, v));
            p.drawLine(pt(15, v), pt(17.5, v));
        }
        break;
    case Kind::Performance: {
        QPolygonF poly;
        poly << pt(2, 11) << pt(6, 11) << pt(8.5, 5) << pt(11.5, 15) << pt(14, 9.5) << pt(18, 9.5);
        p.drawPolyline(poly);
        break;
    }
    case Kind::Settings: {
        p.drawLine(pt(3, 6), pt(17, 6));
        p.drawLine(pt(3, 10), pt(17, 10));
        p.drawLine(pt(3, 14), pt(17, 14));
        p.setBrush(QColor("#13161B"));
        p.drawEllipse(pt(7, 6), 1.8 * u, 1.8 * u);
        p.drawEllipse(pt(13, 10), 1.8 * u, 1.8 * u);
        p.drawEllipse(pt(8.5, 14), 1.8 * u, 1.8 * u);
        break;
    }
    case Kind::Diagnostics:
        p.drawRoundedRect(rect(2.5, 3.5, 15, 13), 2 * u, 2 * u);
        p.drawLine(pt(6, 8), pt(8.8, 10.2));
        p.drawLine(pt(8.8, 10.2), pt(6, 12.4));
        p.drawLine(pt(10.5, 12.4), pt(14, 12.4));
        break;
    case Kind::Play: {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        QPolygonF tri;
        tri << pt(6, 4.2) << pt(15.5, 10) << pt(6, 15.8);
        p.drawPolygon(tri);
        break;
    }
    case Kind::Stop:
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(rect(5, 5, 10, 10), 1.6 * u, 1.6 * u);
        break;
    case Kind::Restart:
        p.drawArc(rect(3.5, 3.5, 13, 13), 40 * 16, 290 * 16);
        p.drawLine(pt(13.8, 3.5), pt(15.8, 6.2));
        p.drawLine(pt(15.8, 6.2), pt(12.6, 6.6));
        break;
    case Kind::Plus:
        p.drawLine(pt(10, 4.2), pt(10, 15.8));
        p.drawLine(pt(4.2, 10), pt(15.8, 10));
        break;
    case Kind::Trash:
        p.drawLine(pt(4, 5.5), pt(16, 5.5));
        p.drawLine(pt(7.8, 3.5), pt(12.2, 3.5));
        p.drawRoundedRect(rect(5.5, 5.5, 9, 11.2), 1.4 * u, 1.4 * u);
        p.drawLine(pt(8.5, 8.6), pt(8.5, 13.8));
        p.drawLine(pt(11.5, 8.6), pt(11.5, 13.8));
        break;
    case Kind::Clone:
        p.drawRoundedRect(rect(7, 3.5, 9.5, 10), 1.5 * u, 1.5 * u);
        p.drawRoundedRect(rect(3.5, 6.5, 9.5, 10), 1.5 * u, 1.5 * u);
        break;
    case Kind::Search:
        p.drawEllipse(pt(9, 9), 5 * u, 5 * u);
        p.drawLine(pt(12.8, 12.8), pt(16.8, 16.8));
        break;
    case Kind::Refresh:
        p.drawArc(rect(3.5, 3.5, 13, 13), 30 * 16, 285 * 16);
        p.drawLine(pt(14.5, 3.6), pt(16.5, 6.8));
        p.drawLine(pt(16.5, 6.8), pt(12.8, 7.1));
        break;
    case Kind::Export:
        p.drawLine(pt(10, 3.2), pt(10, 12));
        p.drawLine(pt(6.8, 6.4), pt(10, 3.2));
        p.drawLine(pt(13.2, 6.4), pt(10, 3.2));
        p.drawLine(pt(4, 13), pt(4, 16.2));
        p.drawLine(pt(4, 16.2), pt(16, 16.2));
        p.drawLine(pt(16, 16.2), pt(16, 13));
        break;
    case Kind::Folder:
        p.drawLine(pt(2.5, 6), pt(2.5, 15.5));
        p.drawLine(pt(2.5, 15.5), pt(17.5, 15.5));
        p.drawLine(pt(17.5, 15.5), pt(17.5, 6.8));
        p.drawLine(pt(17.5, 6.8), pt(10, 6.8));
        p.drawLine(pt(10, 6.8), pt(8.2, 4.5));
        p.drawLine(pt(8.2, 4.5), pt(2.5, 4.5));
        p.drawLine(pt(2.5, 4.5), pt(2.5, 6));
        break;
    case Kind::Gps: {
        p.drawEllipse(pt(10, 8.2), 3 * u, 3 * u);
        p.drawEllipse(pt(10, 8.2), 6 * u, 6 * u);
        p.drawLine(pt(10, 14.2), pt(10, 17.5));
        break;
    }
    case Kind::Battery:
        p.drawRoundedRect(rect(2.5, 6, 13.5, 8), 1.6 * u, 1.6 * u);
        p.drawLine(pt(17.5, 8.5), pt(17.5, 11.5));
        p.setBrush(color);
        p.drawRect(rect(4.8, 8.2, 6.8, 3.6));
        break;
    case Kind::Network:
        p.drawLine(pt(4, 15.5), pt(4, 13));
        p.drawLine(pt(8, 15.5), pt(8, 10.5));
        p.drawLine(pt(12, 15.5), pt(12, 7.8));
        p.drawLine(pt(16, 15.5), pt(16, 5));
        break;
    case Kind::Camera:
        p.drawRoundedRect(rect(2.5, 5.5, 15, 10.5), 2 * u, 2 * u);
        p.drawLine(pt(6.8, 5.5), pt(8, 3.6));
        p.drawLine(pt(8, 3.6), pt(12, 3.6));
        p.drawLine(pt(12, 3.6), pt(13.2, 5.5));
        p.drawEllipse(pt(10, 10.8), 2.7 * u, 2.7 * u);
        break;
    case Kind::Sensors:
        p.drawEllipse(pt(10, 10), 2 * u, 2 * u);
        p.drawArc(rect(5.5, 5.5, 9, 9), 30 * 16, 120 * 16);
        p.drawArc(rect(5.5, 5.5, 9, 9), 210 * 16, 120 * 16);
        p.drawArc(rect(2.5, 2.5, 15, 15), 35 * 16, 110 * 16);
        p.drawArc(rect(2.5, 2.5, 15, 15), 215 * 16, 110 * 16);
        break;
    case Kind::Apps:
        p.drawRoundedRect(rect(3.5, 3.5, 5.2, 5.2), 1.1 * u, 1.1 * u);
        p.drawRoundedRect(rect(11.3, 3.5, 5.2, 5.2), 1.1 * u, 1.1 * u);
        p.drawRoundedRect(rect(3.5, 11.3, 5.2, 5.2), 1.1 * u, 1.1 * u);
        p.drawRoundedRect(rect(11.3, 11.3, 5.2, 5.2), 1.1 * u, 1.1 * u);
        break;
    case Kind::Files:
        p.drawRoundedRect(rect(4.5, 2.8, 11, 14.4), 1.5 * u, 1.5 * u);
        p.drawLine(pt(7.2, 7.2), pt(12.8, 7.2));
        p.drawLine(pt(7.2, 10.4), pt(12.8, 10.4));
        p.drawLine(pt(7.2, 13.6), pt(10.8, 13.6));
        break;
    case Kind::Snapshot:
        p.drawEllipse(pt(10, 10), 6.2 * u, 6.2 * u);
        p.drawLine(pt(10, 6.5), pt(10, 10.2));
        p.drawLine(pt(10, 10.2), pt(12.8, 11.8));
        break;
    case Kind::Rotate:
        p.drawRoundedRect(rect(3.2, 6, 8.8, 11), 1.4 * u, 1.4 * u);
        p.drawArc(rect(7.8, 3, 9, 9), 0, 100 * 16);
        p.drawLine(pt(16.8, 7.2), pt(15, 5.4));
        p.drawLine(pt(16.8, 7.2), pt(18.2, 5.2));
        break;
    case Kind::VolUp:
        p.drawLine(pt(3.5, 8.2), pt(6.5, 8.2));
        p.drawLine(pt(6.5, 8.2), pt(10, 5.2));
        p.drawLine(pt(10, 5.2), pt(10, 14.8));
        p.drawLine(pt(10, 14.8), pt(6.5, 11.8));
        p.drawLine(pt(6.5, 11.8), pt(3.5, 11.8));
        p.drawLine(pt(3.5, 11.8), pt(3.5, 8.2));
        p.drawLine(pt(13.2, 10), pt(17, 10));
        p.drawLine(pt(15.1, 8.1), pt(15.1, 11.9));
        break;
    case Kind::VolDown:
        p.drawLine(pt(3.5, 8.2), pt(6.5, 8.2));
        p.drawLine(pt(6.5, 8.2), pt(10, 5.2));
        p.drawLine(pt(10, 5.2), pt(10, 14.8));
        p.drawLine(pt(10, 14.8), pt(6.5, 11.8));
        p.drawLine(pt(6.5, 11.8), pt(3.5, 11.8));
        p.drawLine(pt(3.5, 11.8), pt(3.5, 8.2));
        p.drawLine(pt(13.2, 10), pt(17, 10));
        break;
    case Kind::Back:
        p.drawLine(pt(13, 4.5), pt(7.2, 10));
        p.drawLine(pt(7.2, 10), pt(13, 15.5));
        break;
    case Kind::Home:
        p.drawEllipse(pt(10, 10), 5.6 * u, 5.6 * u);
        break;
    case Kind::Recents:
        p.drawRoundedRect(rect(4.8, 4.8, 10.4, 10.4), 1.6 * u, 1.6 * u);
        break;
    case Kind::Power:
        p.drawLine(pt(10, 3.5), pt(10, 9.8));
        p.drawArc(rect(4, 4.8, 12, 12), 130 * 16, 280 * 16);
        break;
    case Kind::Phone:
        p.drawRoundedRect(rect(5.5, 2.5, 9, 15), 2 * u, 2 * u);
        p.drawLine(pt(8.5, 15), pt(11.5, 15));
        break;
    case Kind::Tablet:
        p.drawRoundedRect(rect(3, 4, 14, 12), 1.8 * u, 1.8 * u);
        p.drawLine(pt(14.5, 8.8), pt(14.5, 11.2));
        break;
    case Kind::Check:
        p.drawLine(pt(4, 10.5), pt(8.2, 14.5));
        p.drawLine(pt(8.2, 14.5), pt(16, 5.5));
        break;
    case Kind::Warn: {
        QPolygonF tri;
        tri << pt(10, 3.2) << pt(17.2, 16.2) << pt(2.8, 16.2);
        p.drawPolygon(tri);
        p.drawLine(pt(10, 8.2), pt(10, 12));
        p.drawPoint(pt(10, 14.2));
        break;
    }
    }

    p.end();
    return QIcon(pm);
}

} // namespace a2d::ui::icons
