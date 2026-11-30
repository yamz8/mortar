// The page drawing follows Spire's pay application.
#include "bidpdf.h"

#include "csi.h"
#include "money.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFontMetricsF>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("Bid", text); }

constexpr int Dpi = 150;
const QColor Ink(0x1d, 0x1d, 0x1f);
const QColor Faint(0x6e, 0x6e, 0x73);
const QColor Rule(0xd2, 0xd2, 0xd7);
const QColor Shade(0xf2, 0xf2, 0xf4);

QFont font(qreal points, bool bold = false) {
    QFont f;
    f.setPointSizeF(points);
    f.setBold(bold);
    return f;
}

// The language's short date with the full year, as a document that is kept
// for years should have it.
QString dateText(const QDate &date) {
    if (!date.isValid())
        return {};
    QString format = QLocale().dateFormat(QLocale::ShortFormat);
    if (!format.contains("yyyy"))
        format.replace("yy", "yyyy");
    return QLocale().toString(date, format);
}

void pageLayout(QPdfWriter &writer) {
    const bool letter = QLocale().measurementSystem() != QLocale::MetricSystem;
    writer.setResolution(Dpi);
    writer.setPageLayout(QPageLayout(QPageSize(letter ? QPageSize::Letter : QPageSize::A4), QPageLayout::Portrait,
                                     QMarginsF(16, 16, 16, 14), QPageLayout::Millimeter));
}

// Paints in page coordinates, mirrored for right-to-left languages, so the
// layout code reads left to right either way. Content flows down the page
// and onto the next when it doesn't fit.
struct Canvas {
    QPdfWriter &writer;
    QPainter &painter;
    const Estimate &estimate;
    int pages = 0;
    qreal width = 0;
    qreal height = 0;
    qreal y = 0;
    int page = 1;
    bool rtl = false;

    qreal bottom() const { return height - 44; }
    QRectF place(qreal x, qreal top, qreal w, qreal h) const { return QRectF(rtl ? width - x - w : x, top, w, h); }
    int lead() const { return rtl ? Qt::AlignRight : Qt::AlignLeft; }
    int trail() const { return rtl ? Qt::AlignLeft : Qt::AlignRight; }

    void text(qreal x, qreal top, qreal w, qreal h, const QString &value, const QFont &f, const QColor &color,
              int align) {
        painter.setFont(f);
        painter.setPen(color);
        const QRectF rect = place(x, top, w, h);
        painter.drawText(rect, align | Qt::AlignVCenter | Qt::TextSingleLine,
                         QFontMetricsF(f, &writer).elidedText(value, Qt::ElideRight, rect.width()));
    }
    qreal measure(qreal w, const QString &value, const QFont &f) const {
        return QFontMetricsF(f, &writer).boundingRect(QRectF(0, 0, w, 100000), lead() | Qt::TextWordWrap, value).height();
    }
    // Wrapped text from the top of the cursor; moves the cursor below it.
    void paragraph(qreal x, qreal w, const QString &value, const QFont &f, const QColor &color) {
        const qreal h = measure(w, value, f);
        ensure(h);
        painter.setFont(f);
        painter.setPen(color);
        painter.drawText(place(x, y, w, h), lead() | Qt::AlignTop | Qt::TextWordWrap, value);
        y += h;
    }
    void hline(qreal x, qreal top, qreal w, const QColor &color, qreal thickness = 1) {
        painter.setPen(QPen(color, thickness));
        const QRectF r = place(x, top, w, 0);
        painter.drawLine(QPointF(r.left(), top), QPointF(r.right(), top));
    }
    void fill(qreal x, qreal top, qreal w, qreal h, const QColor &color) { painter.fillRect(place(x, top, w, h), color); }

    void footer() {
        const QString name = estimate.info.name.isEmpty() ? tr("Bid") : estimate.info.name;
        text(0, height - 28, width / 2, 28, name, font(8), Faint, lead());
        text(width / 2, height - 28, width / 2, 28,
             tr("Page %1 of %2").arg(QLocale().toString(page), QLocale().toString(std::max(pages, page))), font(8),
             Faint, trail());
    }
    // Starts a new page when the next h of content won't fit on this one.
    void ensure(qreal h) {
        if (y + h <= bottom())
            return;
        footer();
        writer.newPage();
        ++page;
        y = 0;
        text(0, y, width, 36, tr("Bid proposal (continued)"), font(10, true), Faint, lead());
        y += 48;
    }
};

void render(Canvas &c, const Costing &costing) {
    const Estimate &e = c.estimate;
    const EstimateInfo &info = e.info;
    auto money = [&](Cents value) { return formatMoney(value, info.currency); };
    const qreal w = c.width;

    c.text(0, c.y, w, 52, tr("Bid proposal"), font(20, true), Ink, c.lead());
    c.y += 60;
    c.hline(0, c.y, w, Ink, 2.5);
    c.y += 18;

    // Who and what, in three columns of label and value.
    struct Field { QString label; QString value; };
    const QList<QList<Field>> columns = {
        {{tr("To"), info.client}, {tr("Project"), info.name}},
        {{tr("From"), info.contractor}, {tr("Location"), info.location}},
        {{tr("Prepared by"), info.estimator}, {tr("Bid date"), dateText(info.bidDate.isValid() ? info.bidDate : QDate::currentDate())}},
    };
    const qreal colWidth = (w - 40) / 3;
    for (int col = 0; col < columns.size(); ++col)
        for (int row = 0; row < columns[col].size(); ++row) {
            const qreal x = col * (colWidth + 20), top = c.y + row * 66;
            c.text(x, top, colWidth, 22, columns[col][row].label.toUpper(), font(7, true), Faint, c.lead());
            c.text(x, top + 22, colWidth, 34, columns[col][row].value.isEmpty() ? "—" : columns[col][row].value,
                   font(10.5), Ink, c.lead());
        }
    c.y += 2 * 66 + 10;
    c.hline(0, c.y, w, Rule);
    c.y += 26;

    // The sum, before the breakdown, as the one number the reader is after.
    c.paragraph(0, w, tr("We propose to furnish the labor, materials, and equipment for the work below for the sum of:"),
                font(10), Ink);
    c.y += 14;
    c.fill(0, c.y, w, 76, Shade);
    c.text(20, c.y, w * .5, 76, tr("Total bid"), font(12, true), Ink, c.lead());
    c.text(w * .4, c.y, w * .6 - 20, 76, money(costing.total), font(20, true), Ink, c.trail());
    c.y += 76 + 34;

    // The breakdown by division.
    const qreal codeW = 70, amountW = w * .24;
    auto row = [&](const QString &code, const QString &label, const QString &amount, bool bold, bool shaded) {
        const qreal h = 38;
        c.ensure(h);
        if (shaded)
            c.fill(0, c.y, w, h, Shade);
        c.text(10, c.y, codeW - 10, h, code, font(9.5, bold), bold ? Ink : Faint, c.lead());
        c.text(codeW, c.y, w - codeW - amountW - 20, h, label, font(9.5, bold), Ink, c.lead());
        c.text(w - amountW - 10, c.y, amountW, h, amount, font(9.5, bold), Ink, c.trail());
        c.y += h;
        c.hline(0, c.y, w, Rule);
    };
    c.ensure(38 * 3);
    row(tr("Div."), tr("Work"), e.showMarkups ? tr("Cost") : tr("Amount"), true, true);
    if (e.showMarkups) {
        for (const auto &d : costing.divisions)
            row(d.division, divisionName(d.division), money(d.cost.total()), false, false);
        row({}, tr("Direct cost"), money(costing.direct.total()), true, false);
        row({}, tr("Overhead (%1)").arg(formatPercent(e.overhead)), money(costing.overhead), false, false);
        row({}, tr("Profit (%1)").arg(formatPercent(e.profit)), money(costing.profit), false, false);
    } else {
        for (const auto &line : divisionValues(costing))
            row(line.code, divisionName(line.code), money(line.amount), false, false);
    }
    // Allowances after the markups, since none are added to them.
    for (const auto &a : e.allowances)
        row(a.division, tr("Allowance: %1").arg(a.description), money(a.amount), false, false);
    row({}, tr("Total bid"), money(costing.total), true, true);
    if (costing.accepted != 0)
        row({}, tr("Contract with accepted alternates"), money(costing.contract), true, false);
    if (!e.allowances.isEmpty()) {
        c.y += 10;
        c.paragraph(0, w, tr("Allowances are included in the total bid. The contract sum is adjusted by the difference "
                             "between each allowance and the actual cost of the work it covers."),
                    font(8.5), Faint);
    }
    c.y += 40;

    // Alternates, each to be taken or not; none are in the total.
    if (!e.alternates.isEmpty()) {
        c.ensure(36 + 42 + 38 * 2);
        c.text(0, c.y, w, 36, tr("Alternates"), font(11, true), Ink, c.lead());
        c.y += 40;
        c.paragraph(0, w, tr("Not included in the total bid. Mark each alternate accepted or declined."), font(9),
                    Faint);
        c.y += 12;
        const qreal boxW = 200, priceW = w * .2;
        auto altRow = [&](const QString &number, const QString &label, const QString &price, bool header, bool accepted) {
            const qreal h = 38;
            c.ensure(h);
            if (header)
                c.fill(0, c.y, w, h, Shade);
            const QFont f = font(9.5, header);
            c.text(10, c.y, codeW - 10, h, number, f, header ? Ink : Faint, c.lead());
            c.text(codeW, c.y, w - codeW - priceW - boxW - 30, h, label, f, Ink, c.lead());
            c.text(w - boxW - priceW - 20, c.y, priceW, h, price, f, Ink, c.trail());
            // A box to tick under each of Accepted and Declined.
            for (int k = 0; k < 2; ++k) {
                const qreal centre = w - boxW + 50 + k * 100;
                if (header) {
                    c.text(centre - 50, c.y, 100, h, k == 0 ? tr("Accepted") : tr("Declined"), font(8, true), Ink,
                           Qt::AlignHCenter);
                } else {
                    c.painter.setPen(QPen(Ink, 1));
                    c.painter.setBrush(Qt::NoBrush);
                    const QRectF box = c.place(centre - 7, c.y + h / 2 - 7, 14, 14);
                    c.painter.drawRect(box);
                    // Already taken, so the sheet the owner signs matches the
                    // contract and the schedule of values.
                    if (accepted && k == 0) {
                        c.painter.drawLine(QPointF(box.left() + 3, box.center().y()),
                                           QPointF(box.center().x() - 1, box.bottom() - 3));
                        c.painter.drawLine(QPointF(box.center().x() - 1, box.bottom() - 3),
                                           QPointF(box.right() - 3, box.top() + 3));
                    }
                }
            }
            c.y += h;
            c.hline(0, c.y, w, Rule);
        };
        altRow(tr("No."), tr("Alternate"), tr("Price"), true, false);
        for (int i = 0; i < e.alternates.size(); ++i) {
            const Alternate &a = e.alternates[i];
            const QString price = a.amount < 0 ? tr("Deduct %1").arg(money(-a.amount)) : tr("Add %1").arg(money(a.amount));
            altRow(QLocale().toString(i + 1), a.description, price, false, a.accepted);
        }
        c.y += 40;
    }

    if (!info.notes.trimmed().isEmpty()) {
        c.ensure(90);
        c.text(0, c.y, w, 36, tr("Inclusions, exclusions, and terms"), font(11, true), Ink, c.lead());
        c.y += 42;
        // Paragraph by paragraph, so long notes run onto the next page.
        for (const QString &paragraph : info.notes.split('\n')) {
            if (paragraph.trimmed().isEmpty()) {
                c.y += 14;
                continue;
            }
            c.paragraph(0, w, paragraph, font(9.5), Ink);
            c.y += 6;
        }
        c.y += 34;
    }

    // Acceptance, with a line to sign for each side.
    c.ensure(200);
    c.text(0, c.y, w, 36, tr("Acceptance"), font(11, true), Ink, c.lead());
    c.y += 40;
    c.paragraph(0, w, tr("The prices, specifications, and conditions above are accepted, and the work is authorized as "
                         "described."),
                font(9), Faint);
    c.y += 70;
    const qreal half = (w - 60) / 2;
    for (int side = 0; side < 2; ++side) {
        const qreal x = side * (half + 60);
        c.hline(x, c.y, half * .66, Ink);
        c.hline(x + half * .72, c.y, half * .28, Ink);
        c.text(x, c.y + 4, half * .66, 26,
               side == 0 ? tr("Accepted by %1").arg(info.client).trimmed() : tr("For %1").arg(info.contractor).trimmed(),
               font(8), Faint, c.lead());
        c.text(x + half * .72, c.y + 4, half * .28, 26, tr("Date"), font(8), Faint, c.lead());
    }
    c.y += 40;
    c.footer();
}

int paint(QPdfWriter &writer, const Estimate &estimate, const Costing &costing, int pages) {
    pageLayout(writer);
    writer.setTitle(estimate.info.name.isEmpty() ? tr("Bid proposal") : tr("Bid proposal: %1").arg(estimate.info.name));
    writer.setCreator("Mortar");
    QPainter painter(&writer);
    Canvas canvas{writer, painter, estimate, pages};
    const QRect page = writer.pageLayout().paintRectPixels(writer.resolution());
    canvas.width = page.width();
    canvas.height = page.height();
    canvas.rtl = QLocale().textDirection() == Qt::RightToLeft;
    render(canvas, costing);
    painter.end();
    return canvas.page;
}
}

bool writeBid(const Estimate &estimate, const Costing &costing, const QString &path, QString *error) {
    // Laid out once to count the pages for the footers, then for real.
    QBuffer scratch;
    scratch.open(QIODevice::WriteOnly);
    int pages = 0;
    {
        QPdfWriter writer(&scratch);
        pages = paint(writer, estimate, costing, 0);
    }
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = tr("Could not write %1: %2").arg(path, file.errorString());
        return false;
    }
    {
        QPdfWriter writer(&file);
        paint(writer, estimate, costing, pages);
    }
    if (!file.commit()) {
        *error = tr("Could not write %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}
