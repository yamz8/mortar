#include "money.h"

#include "csv.h"

#include <cmath>

QString formatMoney(Cents cents, const QString &currency, const QLocale &locale) {
    return locale.toCurrencyString(double(cents) / 100.0, currency, 2);
}

QString formatPercent(double percent, const QLocale &locale) {
    // Rounding first keeps a tiny negative remainder from printing as -0%.
    const double rounded = std::round(percent * 100) / 100;
    return formatQuantity(rounded == 0 ? 0.0 : rounded, locale) + locale.percent();
}

QString formatQuantity(double value, const QLocale &locale) {
    QString text = locale.toString(value, 'f', 3);
    const QString point = locale.decimalPoint();
    if (text.contains(point)) {
        while (text.endsWith('0'))
            text.chop(1);
        if (text.endsWith(point))
            text.chop(point.size());
    }
    return text;
}

bool parseMoney(const QString &text, Cents *cents) {
    double value = 0;
    if (!parseNumber(text, &value) || !std::isfinite(value) || std::fabs(value) > 1e13)
        return false;
    *cents = std::llround(value * 100);
    return true;
}
