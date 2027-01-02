// The drawing style and some of the outlines come from Folio (MIT, David Heinemeier Hansson).
#include "Icons.h"

#include "omarchy/Theme.h"

#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>

namespace {
// Outlines on a 24×24 grid, in SVG path syntax. `outline` reads only the commands used here:
// M L H V C Z, their lowercase forms, and O cx cy r for a circle.
const QHash<QByteArray, const char*>& outlines()
{
    static const QHash<QByteArray, const char*> all{
        {"sidebar", "M3 5h18v14H3zM9 5v14"},
        {"menu", "M4 6h16M4 12h16M4 18h16"},
        {"search", "O 10.5 10.5 6.5M15.5 15.5L21 21"},
        {"save", "M4 4h13l3 3v13H4zM8 4v5h7V4M8 20v-6h8v6"},
        {"present", "M3 4h18v12H3zM12 16v4M8 20h8M10 7.5v5l4.5-2.5z"},
        {"hand", "M12 3v18M3 12h18M9 6l3-3 3 3M9 18l3 3 3-3M6 9l-3 3 3 3M18 9l3 3-3 3"},
        {"select", "M9 4h2l1 1 1-1h2M9 20h2l1-1 1 1h2M12 5v14"},
        {"highlight", "M9 14l-3 3v2h4l1.5-1.5M9 14l7-10 5 4-9 9.5zM3 22h18"},
        {"underline", "M7 4v7c0 6 10 6 10 0V4M5 21h14"},
        {"strike", "M17 7c-1-4-10-4-10 .5 0 2 1.5 3 4 4.5M4 12h16M14.5 14.5c4 3 .5 5.5-3 5.5-3 0-4.5-1.5-5-3.5"},
        {"bold", "M6 20V4h7c2.2 0 4 1.8 4 4c0 2.2-1.8 4-4 4H6M13 12h1c2.2 0 4 1.8 4 4c0 2.2-1.8 4-4 4H6"},
        {"italic", "M10 4h8M6 20h8M14 4L10 20"},
        {"list-bullet", "M4 6h.01M4 12h.01M4 18h.01M9 6h11M9 12h11M9 18h11"},
        {"list-number", "M4 5h1.5v4.5M4 9.5h3M4 15.5c0-1.5 3-1.5 3 0c0 1.5-3 1.5-3 3.5h3M11 6h9M11 12h9M11 18h9"},
        {"trash", "M4 6h16M9 6V4h6v2M6 6l1 14h10l1-14M10 10v6M14 10v6"},
        {"note", "M4 4h16v12h-9l-4 4v-4H4zM8 8.5h8M8 12h5"},
        {"text", "M5 8V5h14v3M12 5v14M9 19h6"},
        {"pen", "M4 20l1-5L16 4l4 4L9 19zM13 7l4 4"},
        {"eraser", "M8 19l-5-5L13 4l7 7-8 8zM8 9l7 7M8 19h12"},
        {"pages", "M6 3h8l4 4v14H6zM14 3v4h4"},
        {"outline", "M4 6h16M8 12h12M8 18h12M4 12h.01M4 18h.01"},
        {"bookmark", "M6 4h12v16l-6-4.5L6 20z"},
        {"up", "M6 15l6-6 6 6"},
        {"down", "M6 9l6 6 6-6"},
        {"back", "M15 6l-6 6 6 6"},
        {"forward", "M9 6l6 6-6 6"},
        {"close", "M6 6l12 12M18 6L6 18"},
        {"check", "M5 12l5 5 9-10"},
        {"plus", "M12 5v14M5 12h14"},
        {"minus", "M5 12h14"},
        {"fit", "M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5"},
        {"printer", "M7 9V3h10v6M7 17H3V9h18v8h-4M7 14h10v7H7z"},
        {"warning", "M12 4l9 16H3zM12 10v5M12 17.5v.01"},
        {"info", "O 12 12 9M12 11v5M12 7.5v.01"},
        {"error", "O 12 12 9M9 9l6 6M15 9l-6 6"},
        {"question", "O 12 12 9M9.5 9.5c0-3.5 5-3.5 5-.5 0 2-2.5 2-2.5 4.5M12 16.5v.01"},
    };
    return all;
}

QPainterPath outline(const char* d)
{
    QPainterPath path;
    char command = 0;
    const char* s = d;
    const auto number = [&s] {
        while (*s == ' ' || *s == ',') ++s;
        // One sign, digits and one point: "-.5" and "3-3" need no separators.
        QByteArray n;
        if (*s == '-') n += *s++;
        for (bool point = false; (*s >= '0' && *s <= '9') || (*s == '.' && !point); ++s) {
            point |= *s == '.';
            n += *s;
        }
        return n.toDouble();
    };
    while (*s) {
        if (*s == ' ') {
            ++s;
            continue;
        }
        if ((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z')) command = *s++;
        const bool relative = command >= 'a';
        const QPointF from = path.currentPosition();
        const QPointF origin = relative ? from : QPointF();
        const auto point = [&] {
            const double x = number();
            return origin + QPointF(x, number());
        };
        switch (relative ? char(command - 'a' + 'A') : command) {
        case 'M':
            path.moveTo(point());
            command = relative ? 'l' : 'L';   // further pairs are lines
            break;
        case 'L': path.lineTo(point()); break;
        case 'H': path.lineTo(origin.x() + number(), from.y()); break;
        case 'V': path.lineTo(from.x(), origin.y() + number()); break;
        case 'C': {
            const QPointF a = point(), b = point();
            path.cubicTo(a, b, point());
            break;
        }
        case 'O': {
            const QPointF center = point();
            const double r = number();
            path.addEllipse(center, r, r);
            break;
        }
        case 'Z': path.closeSubpath(); break;
        default: return path;   // a typo above
        }
    }
    return path;
}

class ThemeIconEngine : public QIconEngine {
public:
    explicit ThemeIconEngine(QByteArray name) : m_name(std::move(name)) {}

    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        const ThemeLook& l = look();
        drawOmarchyIcon(p, m_name.constData(), rect,
                        mode == QIcon::Disabled ? l.line(90) : state == QIcon::On ? l.accent : l.foreground);
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, QRect(QPoint(), size), mode, state);
        return pm;
    }
    QIconEngine* clone() const override { return new ThemeIconEngine(m_name); }
    bool isNull() override { return false; }

private:
    QByteArray m_name;
};
}

QIcon omarchyIcon(const char* name)
{
    Q_ASSERT(outlines().contains(name));
    return QIcon(new ThemeIconEngine(name));
}

void drawOmarchyIcon(QPainter* p, const char* name, const QRectF& rect, const QColor& color)
{
    const double size = std::min(rect.width(), rect.height());
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(rect.center().x() - size / 2, rect.center().y() - size / 2);
    p->scale(size / 24, size / 24);
    // Square ends in a square theme, round ones where windows are rounded.
    const bool round = look().radius > 0;
    p->setPen(QPen(color, 1.6, Qt::SolidLine, round ? Qt::RoundCap : Qt::SquareCap,
                   round ? Qt::RoundJoin : Qt::MiterJoin));
    p->setBrush(Qt::NoBrush);
    p->drawPath(outline(outlines().value(name, "")));
    p->restore();
}
