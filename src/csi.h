#pragma once

#include <QList>
#include <QString>

// The MasterFormat divisions estimates are broken down by, in the
// language's own words where there is a translation.
QString divisionName(const QString &division);
// "09 Finishes", or "Unassigned" for costs without a division.
QString divisionTitle(const QString &division);
// Every division MasterFormat numbers, for the help text and tests.
QList<QString> divisionNumbers();
