#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// One record of a CSV file, with the line it starts on for messages.
struct CsvRecord {
    int line = 0;
    QStringList fields;
};

// Reads CSV text as spreadsheets write it: commas, semicolons, or tabs
// (whichever the first line uses most), quoted fields with doubled quotes and
// line breaks inside them, and a byte order mark at the start.
QList<CsvRecord> parseCsv(QString text);

// A field as a spreadsheet reads it: quoted when it must be, and never taken
// for a formula, since names come from whoever typed them.
QString csvField(QString value);

// Headings compared the way people write them: lowercase letters and digits
// only, so "Unit price", "unit_price" and "UNIT PRICE" are the same.
QString normalizeHeading(const QString &heading);

// How a file writes its decimals: 1,234.5 or 1.234,5. Auto decides per
// number, which is right unless a number is ambiguous on its own (1.240).
enum class Decimals { Auto, Point, Comma };

// Reads a number the way spreadsheets and people write it: 1,234.50,
// 1.234,50, $1 234, 12 %, or (12.00) for a negative. False when it is not a
// number.
bool parseNumber(const QString &text, double *value, Decimals decimals = Decimals::Auto);

// Decides how a whole column of numbers writes its decimals, from the cells
// that can only be read one way.
Decimals detectDecimals(const QStringList &cells);
