//
// Created by ben domnick on 5/6/26.
//

#include "PdfReport.h"

#include <QDateTime>
#include <QFontMetricsF>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>

#include <algorithm>
#include <cmath>

namespace {

// QPdfWriter is set to 72 DPI so 1 device pixel = 1 PostScript point (1/72 in).
// Every constant below is therefore in points unless noted.

namespace fs {
    constexpr double pageTitle      = 24;
    constexpr double pageSubtitle   = 9.5;
    constexpr double sectionTitle   = 13;
    constexpr double body           = 9.5;
    constexpr double small          = 8;
    constexpr double tiny           = 7.5;
    constexpr double cardLabel      = 8;
    constexpr double cardValue      = 24;
    constexpr double cardDetail     = 8.5;
    constexpr double chartTitle     = 10.5;
    constexpr double chartAxis      = 7.5;
}

namespace dim {
    constexpr double headerTitleH        = 30;
    constexpr double headerSubH          = 14;
    constexpr double headerRuleGap       = 6;
    constexpr double afterHeader         = 22;

    constexpr double cardH               = 70;
    constexpr double cardGap             = 12;
    constexpr double afterCards          = 26;

    constexpr double sectionTitleH       = 16;
    constexpr double sectionRuleGap      = 4;
    constexpr double afterSectionTitle   = 14;

    constexpr double chartH              = 175;
    constexpr double chartGap            = 16;
    constexpr double afterCharts         = 26;

    constexpr double tableHeaderH        = 22;
    constexpr double rowH                = 20;

    constexpr double footerReserve       = 28;
}

namespace col {
    const QColor ink(36, 40, 50);
    const QColor body(58, 64, 78);
    const QColor muted(128, 132, 145);
    const QColor rule(220, 222, 230);
    const QColor strongRule(180, 188, 205);
    const QColor rowAlt(248, 249, 252);
    const QColor cardBg(248, 249, 252);
    const QColor cardBorder(225, 228, 236);
    const QColor accent(70, 90, 130);

    const QColor systolic(196, 60, 70);
    const QColor diastolic(46, 120, 196);
    const QColor pulse(150, 90, 170);
}

QString formatDateTime(const QDateTime &dt)
{
    return QLocale::c().toString(dt, "MMM d, yyyy  HH:mm");
}

QString formatDate(const QDateTime &dt)
{
    return QLocale::c().toString(dt, "MMM d, yyyy");
}

struct Range { double lo, hi; };

Range niceRange(double lo, double hi)
{
    if (!std::isfinite(lo) || !std::isfinite(hi) || lo >= hi)
        return {lo - 5, hi + 5};
    const double pad = std::max(2.0, (hi - lo) * 0.18);
    double rLo = std::floor((lo - pad) / 5.0) * 5.0;
    double rHi = std::ceil((hi + pad) / 5.0) * 5.0;
    if (rHi - rLo < 10) rHi = rLo + 10;
    return {rLo, rHi};
}

QFont sized(const QPainter &p, double pt, bool bold = false)
{
    QFont f = p.font();
    f.setPointSizeF(pt);
    f.setBold(bold);
    return f;
}

struct Stats { double mean = 0, lo = 0, hi = 0; int n = 0; };

Stats computeStats(const QList<BpMeasurement> &m,
                   std::function<double(const BpMeasurement &)> pick,
                   std::function<bool(const BpMeasurement &)> has)
{
    Stats s;
    double sum = 0;
    s.lo = std::numeric_limits<double>::infinity();
    s.hi = -std::numeric_limits<double>::infinity();
    for (const auto &x : m) {
        if (has && !has(x)) continue;
        const double v = pick(x);
        if (!std::isfinite(v)) continue;
        sum += v;
        s.lo = std::min(s.lo, v);
        s.hi = std::max(s.hi, v);
        ++s.n;
    }
    s.mean = s.n > 0 ? sum / s.n : std::nan("");
    return s;
}

void drawTrend(QPainter &p, const QRectF &area,
               const QList<BpMeasurement> &m,
               const QString &title,
               const QString &unit,
               std::function<double(const BpMeasurement &)> pick,
               std::function<bool(const BpMeasurement &)> has,
               const QColor &lineColor)
{
    p.save();

    p.setFont(sized(p, fs::chartTitle, true));
    p.setPen(col::ink);
    p.drawText(QRectF(area.left(), area.top(), area.width(), 14),
               Qt::AlignLeft | Qt::AlignVCenter, title);
    p.setFont(sized(p, fs::small));
    p.setPen(col::muted);
    p.drawText(QRectF(area.left(), area.top(), area.width(), 14),
               Qt::AlignRight | Qt::AlignVCenter, unit);

    const double yLabelW = 28;
    const double xLabelH = 14;
    QRectF plot(area.left() + yLabelW,
                area.top() + 20,
                area.width() - yLabelW - 4,
                area.height() - 20 - xLabelH - 6);

    p.setPen(QPen(col::rule, 0.5));
    p.setBrush(Qt::NoBrush);
    p.drawRect(plot);

    double minV = std::numeric_limits<double>::infinity();
    double maxV = -std::numeric_limits<double>::infinity();
    for (const auto &x : m) {
        if (has && !has(x)) continue;
        const double v = pick(x);
        if (!std::isfinite(v)) continue;
        minV = std::min(minV, v);
        maxV = std::max(maxV, v);
    }

    if (!std::isfinite(minV) || !std::isfinite(maxV)) {
        p.setPen(col::muted);
        p.setFont(sized(p, fs::small));
        p.drawText(plot, Qt::AlignCenter, "no data");
        p.restore();
        return;
    }

    const Range yr = niceRange(minV, maxV);
    const qint64 t0 = m.first().measuredAt.toSecsSinceEpoch();
    const qint64 t1 = m.last().measuredAt.toSecsSinceEpoch();
    const double dt = std::max<qint64>(1, t1 - t0);

    auto xPos = [&](const QDateTime &t) {
        return plot.left() + plot.width() * double(t.toSecsSinceEpoch() - t0) / dt;
    };
    auto yPos = [&](double v) {
        return plot.bottom() - plot.height() * (v - yr.lo) / (yr.hi - yr.lo);
    };

    p.setFont(sized(p, fs::chartAxis));
    const int ticks = 4;
    for (int i = 0; i <= ticks; ++i) {
        const double v = yr.lo + (yr.hi - yr.lo) * i / ticks;
        const double y = yPos(v);
        if (i != 0 && i != ticks) {
            p.setPen(QPen(col::rule, 0.4, Qt::DotLine));
            p.drawLine(QPointF(plot.left() + 0.5, y), QPointF(plot.right() - 0.5, y));
        }
        p.setPen(col::muted);
        p.drawText(QRectF(area.left(), y - 6, yLabelW - 4, 12),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(int(std::round(v))));
    }

    p.setPen(col::muted);
    auto xLabel = [&](double frac, Qt::Alignment align) {
        const QDateTime t = QDateTime::fromSecsSinceEpoch(t0 + qint64(dt * frac));
        const QString s = QLocale::c().toString(t, "MMM d");
        const double x = plot.left() + frac * plot.width();
        QRectF box(x - 50, plot.bottom() + 3, 100, xLabelH);
        p.drawText(box, align | Qt::AlignTop, s);
    };
    xLabel(0.0, Qt::AlignLeft);
    if (m.size() > 2) xLabel(0.5, Qt::AlignHCenter);
    xLabel(1.0, Qt::AlignRight);

    QPainterPath path;
    bool first = true;
    QList<QPointF> drawn;
    for (const auto &x : m) {
        if (has && !has(x)) continue;
        const double v = pick(x);
        if (!std::isfinite(v)) continue;
        const QPointF pt(xPos(x.measuredAt), yPos(v));
        drawn.append(pt);
        if (first) { path.moveTo(pt); first = false; }
        else        path.lineTo(pt);
    }
    p.setPen(QPen(lineColor, 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);

    p.setPen(Qt::NoPen);
    p.setBrush(lineColor);
    for (const auto &pt : drawn)
        p.drawEllipse(pt, 2.0, 2.0);

    p.restore();
}

void drawStatsCard(QPainter &p, const QRectF &r, const QString &label,
                   const Stats &s, const QString &unit, const QColor &accent)
{
    p.save();

    QPainterPath rounded;
    rounded.addRoundedRect(r, 4, 4);
    p.setPen(QPen(col::cardBorder, 0.6));
    p.setBrush(col::cardBg);
    p.drawPath(rounded);

    p.setPen(Qt::NoPen);
    p.setBrush(accent);
    p.drawRect(QRectF(r.left() + 0.5, r.top() + 10, 3, r.height() - 20));

    QRectF inner = r.adjusted(14, 10, -12, -10);

    p.setFont(sized(p, fs::cardLabel, true));
    p.setPen(col::muted);
    p.drawText(QRectF(inner.left(), inner.top(), inner.width(), 11),
               Qt::AlignLeft | Qt::AlignVCenter, label.toUpper());

    if (s.n == 0) {
        p.setFont(sized(p, 16));
        p.setPen(col::muted);
        p.drawText(QRectF(inner.left(), inner.top() + 16, inner.width(), 26),
                   Qt::AlignLeft | Qt::AlignVCenter, "—");
        p.restore();
        return;
    }

    p.setFont(sized(p, fs::cardValue, true));
    p.setPen(col::ink);
    const QString meanStr = QString::number(s.mean, 'f', 1);
    QFontMetricsF fm(p.font());
    const double meanW = fm.horizontalAdvance(meanStr);
    const double valueY = inner.top() + 14;
    p.drawText(QRectF(inner.left(), valueY, meanW + 4, fs::cardValue + 4),
               Qt::AlignLeft | Qt::AlignVCenter, meanStr);

    p.setFont(sized(p, fs::cardDetail));
    p.setPen(col::muted);
    p.drawText(QRectF(inner.left() + meanW + 5, valueY + 8,
                      inner.right() - inner.left() - meanW - 5, fs::cardValue - 4),
               Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("avg %1").arg(unit));

    p.setFont(sized(p, fs::cardDetail));
    p.setPen(col::muted);
    p.drawText(QRectF(inner.left(), inner.bottom() - 12, inner.width(), 12),
               Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("range %1 – %2  ·  n=%3")
                   .arg(s.lo, 0, 'f', 1)
                   .arg(s.hi, 0, 'f', 1)
                   .arg(s.n));

    p.restore();
}

double drawHeader(QPainter &p, double pageW, const QList<BpMeasurement> &m)
{
    p.setFont(sized(p, fs::pageTitle, true));
    p.setPen(col::ink);
    p.drawText(QRectF(0, 0, pageW, dim::headerTitleH),
               Qt::AlignLeft | Qt::AlignVCenter,
               "Blood Pressure Report");

    p.setFont(sized(p, fs::pageSubtitle));
    p.setPen(col::muted);
    QString subtitle = QStringLiteral("Generated %1   ·   %2 measurement%3")
        .arg(formatDateTime(QDateTime::currentDateTime()))
        .arg(m.size())
        .arg(m.size() == 1 ? "" : "s");
    if (!m.isEmpty()) {
        subtitle += QStringLiteral("   ·   %1 — %2")
            .arg(formatDate(m.first().measuredAt),
                 formatDate(m.last().measuredAt));
    }
    p.drawText(QRectF(0, dim::headerTitleH, pageW, dim::headerSubH),
               Qt::AlignLeft | Qt::AlignVCenter, subtitle);

    const double y = dim::headerTitleH + dim::headerSubH + dim::headerRuleGap;
    p.setPen(QPen(col::accent, 1.2));
    p.drawLine(QPointF(0, y), QPointF(pageW, y));
    return y + dim::afterHeader;
}

double drawSectionTitle(QPainter &p, double y, double pageW, const QString &t)
{
    p.setFont(sized(p, fs::sectionTitle, true));
    p.setPen(col::ink);
    p.drawText(QRectF(0, y, pageW, dim::sectionTitleH),
               Qt::AlignLeft | Qt::AlignVCenter, t);

    const double ruleY = y + dim::sectionTitleH + dim::sectionRuleGap;
    p.setPen(QPen(col::rule, 0.5));
    p.drawLine(QPointF(0, ruleY), QPointF(pageW, ruleY));
    return ruleY + dim::afterSectionTitle - dim::sectionRuleGap;
}

double drawTableHeader(QPainter &p, double y, double pageW,
                       const QList<double> &cols,
                       const QStringList &headers)
{
    p.fillRect(QRectF(0, y, pageW, dim::tableHeaderH), col::cardBg);
    p.setFont(sized(p, fs::small, true));
    p.setPen(col::muted);

    double x = 0;
    for (int i = 0; i < headers.size(); ++i) {
        const Qt::Alignment a = (i == 0) ? Qt::AlignLeft : Qt::AlignRight;
        p.drawText(QRectF(x + 8, y, cols[i] - 16, dim::tableHeaderH),
                   a | Qt::AlignVCenter, headers[i].toUpper());
        x += cols[i];
    }
    p.setPen(QPen(col::strongRule, 0.6));
    p.drawLine(QPointF(0, y + dim::tableHeaderH),
               QPointF(pageW, y + dim::tableHeaderH));
    return y + dim::tableHeaderH;
}

void drawFooter(QPainter &p, double pageW, double pageH, int pageNum)
{
    p.setPen(QPen(col::rule, 0.5));
    p.drawLine(QPointF(0, pageH - 18), QPointF(pageW, pageH - 18));

    p.setFont(sized(p, fs::tiny));
    p.setPen(col::muted);
    p.drawText(QRectF(0, pageH - 14, pageW, 12),
               Qt::AlignLeft | Qt::AlignVCenter, "HeartPrint");
    p.drawText(QRectF(0, pageH - 14, pageW, 12),
               Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("Page %1").arg(pageNum));
}

} // namespace

bool PdfReport::generate(const QList<BpMeasurement> &measurements,
                         const QString &outPath)
{
    QPdfWriter writer(outPath);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(20, 18, 20, 18), QPageLayout::Millimeter);
    writer.setResolution(72); // 1 device pixel = 1 PostScript point
    writer.setTitle("HeartPrint Blood Pressure Report");
    writer.setCreator("HeartPrint");

    QPainter p(&writer);
    if (!p.isActive()) return false;
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const double pageW = writer.width();
    const double pageH = writer.height();

    int pageNum = 1;
    double y = drawHeader(p, pageW, measurements);

    auto pickSys = [](const BpMeasurement &x) { return x.systolic; };
    auto pickDia = [](const BpMeasurement &x) { return x.diastolic; };
    auto pickPul = [](const BpMeasurement &x) { return x.pulse; };
    auto always = [](const BpMeasurement &) { return true; };
    auto hasPulse = [](const BpMeasurement &x) { return x.hasPulse; };

    const Stats sSys = computeStats(measurements, pickSys, always);
    const Stats sDia = computeStats(measurements, pickDia, always);
    const Stats sPul = computeStats(measurements, pickPul, hasPulse);

    const double cardW = (pageW - dim::cardGap * 2) / 3.0;
    drawStatsCard(p, QRectF(0, y, cardW, dim::cardH),
                  "Systolic", sSys, "mmHg", col::systolic);
    drawStatsCard(p, QRectF(cardW + dim::cardGap, y, cardW, dim::cardH),
                  "Diastolic", sDia, "mmHg", col::diastolic);
    drawStatsCard(p, QRectF((cardW + dim::cardGap) * 2, y, cardW, dim::cardH),
                  "Pulse", sPul, "bpm", col::pulse);
    y += dim::cardH + dim::afterCards;

    y = drawSectionTitle(p, y, pageW, "Trends");

    const double chartW = (pageW - dim::chartGap) / 2.0;
    drawTrend(p, QRectF(0, y, chartW, dim::chartH), measurements,
              "Systolic", "mmHg", pickSys, always, col::systolic);
    drawTrend(p, QRectF(chartW + dim::chartGap, y, chartW, dim::chartH), measurements,
              "Diastolic", "mmHg", pickDia, always, col::diastolic);
    y += dim::chartH + dim::afterCharts;

    y = drawSectionTitle(p, y, pageW, "Measurements");

    const QStringList headers = {"Date / time", "Systolic", "Diastolic",
                                 "MAP", "Pulse", "Unit"};
    const QList<double> cols = {pageW * 0.32, pageW * 0.12, pageW * 0.12,
                                pageW * 0.12, pageW * 0.12, pageW * 0.20};

    y = drawTableHeader(p, y, pageW, cols, headers);

    auto sorted = measurements;
    std::sort(sorted.begin(), sorted.end(),
              [](const BpMeasurement &a, const BpMeasurement &b) {
                  return a.measuredAt > b.measuredAt;
              });

    p.setFont(sized(p, fs::body));
    int rowIndex = 0;
    const double bottomLimit = pageH - dim::footerReserve;

    for (const auto &m : sorted) {
        if (y + dim::rowH > bottomLimit) {
            drawFooter(p, pageW, pageH, pageNum++);
            writer.newPage();
            y = 0;

            p.setFont(sized(p, fs::small, true));
            p.setPen(col::muted);
            p.drawText(QRectF(0, y, pageW, 14),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       "BLOOD PRESSURE REPORT");
            p.drawText(QRectF(0, y, pageW, 14),
                       Qt::AlignRight | Qt::AlignVCenter,
                       "Measurements (continued)");
            y += 20;

            y = drawTableHeader(p, y, pageW, cols, headers);
            p.setFont(sized(p, fs::body));
            rowIndex = 0;
        }

        if (rowIndex % 2 == 1)
            p.fillRect(QRectF(0, y, pageW, dim::rowH), col::rowAlt);

        p.setPen(col::body);
        QStringList vals;
        vals << formatDateTime(m.measuredAt)
             << QString::number(m.systolic, 'f', 1)
             << QString::number(m.diastolic, 'f', 1)
             << QString::number(m.meanArterial, 'f', 1)
             << (m.hasPulse ? QString::number(m.pulse, 'f', 0) : QStringLiteral("—"))
             << m.unit;

        double x = 0;
        for (int i = 0; i < vals.size(); ++i) {
            const Qt::Alignment a = (i == 0) ? Qt::AlignLeft : Qt::AlignRight;
            p.drawText(QRectF(x + 8, y, cols[i] - 16, dim::rowH),
                       a | Qt::AlignVCenter, vals[i]);
            x += cols[i];
        }
        y += dim::rowH;
        ++rowIndex;
    }

    if (sorted.isEmpty()) {
        p.setFont(sized(p, fs::body));
        p.setPen(col::muted);
        p.drawText(QRectF(0, y + 10, pageW, dim::rowH),
                   Qt::AlignCenter, "No measurements recorded yet.");
    }

    drawFooter(p, pageW, pageH, pageNum);

    p.end();
    return true;
}
