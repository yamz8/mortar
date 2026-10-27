// Number reading follows Spire's Plumb import.
#include "csv.h"

#include <QRegularExpression>

namespace {
QChar detectDelimiter(const QString &line) {
    int counts[3] = {0, 0, 0};
    const QChar candidates[3] = {',', ';', '\t'};
    bool quoted = false;
    for (const QChar c : line) {
        if (c == '"')
            quoted = !quoted;
        else if (!quoted)
            for (int i = 0; i < 3; ++i)
                if (c == candidates[i])
                    counts[i]++;
    }
    int best = 0;
    for (int i = 1; i < 3; ++i)
        if (counts[i] > counts[best])
            best = i;
    return candidates[best];
}
}

QList<CsvRecord> parseCsv(QString text) {
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);
    // A title line above the headings has no delimiters, so the first few
    // lines decide together.
    QChar delimiter = ',';
    int best = 0, looked = 0;
    for (const auto &line : text.split('\n')) {
        if (line.trimmed().isEmpty() || line.trimmed().startsWith('#'))
            continue;
        const QChar candidate = detectDelimiter(line);
        const int count = line.count(candidate);
        if (count > best) {
            best = count;
            delimiter = candidate;
        }
        if (++looked == 5)
            break;
    }

    QList<CsvRecord> out;
    QStringList fields;
    QString field;
    bool quoted = false, any = false;
    int line = 1, start = 1;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (quoted) {
            if (c == '"' && i + 1 < text.size() && text[i + 1] == '"') {
                field += '"';
                ++i;
            } else if (c == '"') {
                quoted = false;
            } else {
                if (c == '\n')
                    ++line;
                field += c;
            }
            continue;
        }
        if (c == '"') {
            quoted = true;
            any = true;
        } else if (c == delimiter) {
            fields << field;
            field.clear();
            any = true;
        } else if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
                ++i;
            if (any || !field.isEmpty()) {
                fields << field;
                out.append({start, fields});
            }
            fields.clear();
            field.clear();
            any = false;
            start = ++line;
        } else {
            field += c;
            any = any || !c.isSpace();
        }
    }
    if (any || !field.isEmpty()) {
        fields << field;
        out.append({start, fields});
    }
    return out;
}

QString csvField(QString value) {
    if (!value.isEmpty() && QString("=+-@").contains(value.front()))
        value.prepend('\'');
    if (value.contains(',') || value.contains('"') || value.contains('\n') || value.contains('\r'))
        value = '"' + value.replace("\"", "\"\"") + '"';
    return value;
}

QString normalizeHeading(const QString &heading) {
    QString key;
    for (const QChar c : heading.toLower())
        if (c.isLetterOrNumber())
            key += c;
    return key;
}

bool parseNumber(const QString &input, double *value, Decimals decimals) {
    QString text = input.trimmed();
    bool negative = false;
    if (text.startsWith('(') && text.endsWith(')')) {
        negative = true;
        text = text.mid(1, text.size() - 2);
    }
    // Currency symbols, spaces (including the narrow no-break ones French
    // uses between thousands), and stray percent or unit marks go.
    QString digits;
    for (const QChar c : text)
        if (c.isDigit() || c == '.' || c == ',' || c == '-')
            digits += c;
    if (digits.startsWith('-')) {
        negative = !negative;
        digits.remove(0, 1);
    }
    if (digits.isEmpty() || digits.contains('-'))
        return false;
    const int lastDot = digits.lastIndexOf('.'), lastComma = digits.lastIndexOf(',');
    if (decimals != Decimals::Auto) {
        digits.remove(decimals == Decimals::Comma ? '.' : ',');
        digits.replace(',', '.');
    } else if (lastDot >= 0 && lastComma >= 0) {
        // Both appear: the later one separates the decimals.
        const QChar thousands = lastDot > lastComma ? ',' : '.';
        digits.remove(thousands);
        digits.replace(',', '.');
    } else if (lastComma >= 0) {
        // A single comma followed by three digits groups thousands
        // (1,250); otherwise it is a decimal comma (12,5).
        const bool grouping = digits.count(',') > 1 || digits.size() - lastComma - 1 == 3;
        if (grouping)
            digits.remove(',');
        else
            digits.replace(',', '.');
    } else if (digits.count('.') > 1) {
        digits.remove('.');
    }
    bool ok = false;
    const double number = digits.toDouble(&ok);
    if (!ok)
        return false;
    *value = negative ? -number : number;
    return true;
}

Decimals detectDecimals(const QStringList &cells) {
    static const QRegularExpression comma(R"(^-?\d{1,3}(\.\d{3})+,\d+$|^-?\d+,(\d{1,2}|\d{4,})$)");
    static const QRegularExpression point(R"(^-?\d{1,3}(,\d{3})+\.\d+$|^-?\d+\.(\d{1,2}|\d{4,})$)");
    static const QRegularExpression strip(R"([^\d.,-])");
    int commas = 0, points = 0;
    for (QString cell : cells) {
        cell.remove(strip);
        commas += comma.match(cell).hasMatch();
        points += point.match(cell).hasMatch();
    }
    return commas > points ? Decimals::Comma : points > commas ? Decimals::Point : Decimals::Auto;
}
