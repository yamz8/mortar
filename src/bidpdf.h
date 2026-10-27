#pragma once

#include <QString>

#include "estimate.h"

// Writes the bid as a PDF: who it is for and from, the total, the cost by
// CSI division (with or without the markups shown, as the estimate says),
// the notes, and a place to accept it. Letter paper where the language
// measures in inches, A4 elsewhere. The file appears whole or not at all.
bool writeBid(const Estimate &estimate, const Costing &costing, const QString &path, QString *error);
