#include "csi.h"

#include <QCoreApplication>
#include <QMap>

namespace {
// MasterFormat 2016 division titles, marked for translation where they are
// listed, so they're looked up by their English text.
const QMap<QString, const char *> &divisions() {
    static const QMap<QString, const char *> map = {
        {"00", QT_TRANSLATE_NOOP("Csi", "Procurement and Contracting Requirements")},
        {"01", QT_TRANSLATE_NOOP("Csi", "General Requirements")},
        {"02", QT_TRANSLATE_NOOP("Csi", "Existing Conditions")},
        {"03", QT_TRANSLATE_NOOP("Csi", "Concrete")},
        {"04", QT_TRANSLATE_NOOP("Csi", "Masonry")},
        {"05", QT_TRANSLATE_NOOP("Csi", "Metals")},
        {"06", QT_TRANSLATE_NOOP("Csi", "Wood, Plastics, and Composites")},
        {"07", QT_TRANSLATE_NOOP("Csi", "Thermal and Moisture Protection")},
        {"08", QT_TRANSLATE_NOOP("Csi", "Openings")},
        {"09", QT_TRANSLATE_NOOP("Csi", "Finishes")},
        {"10", QT_TRANSLATE_NOOP("Csi", "Specialties")},
        {"11", QT_TRANSLATE_NOOP("Csi", "Equipment")},
        {"12", QT_TRANSLATE_NOOP("Csi", "Furnishings")},
        {"13", QT_TRANSLATE_NOOP("Csi", "Special Construction")},
        {"14", QT_TRANSLATE_NOOP("Csi", "Conveying Equipment")},
        {"21", QT_TRANSLATE_NOOP("Csi", "Fire Suppression")},
        {"22", QT_TRANSLATE_NOOP("Csi", "Plumbing")},
        {"23", QT_TRANSLATE_NOOP("Csi", "Heating, Ventilating, and Air Conditioning")},
        {"25", QT_TRANSLATE_NOOP("Csi", "Integrated Automation")},
        {"26", QT_TRANSLATE_NOOP("Csi", "Electrical")},
        {"27", QT_TRANSLATE_NOOP("Csi", "Communications")},
        {"28", QT_TRANSLATE_NOOP("Csi", "Electronic Safety and Security")},
        {"31", QT_TRANSLATE_NOOP("Csi", "Earthwork")},
        {"32", QT_TRANSLATE_NOOP("Csi", "Exterior Improvements")},
        {"33", QT_TRANSLATE_NOOP("Csi", "Utilities")},
        {"34", QT_TRANSLATE_NOOP("Csi", "Transportation")},
        {"35", QT_TRANSLATE_NOOP("Csi", "Waterway and Marine Construction")},
        {"40", QT_TRANSLATE_NOOP("Csi", "Process Interconnections")},
        {"41", QT_TRANSLATE_NOOP("Csi", "Material Processing and Handling Equipment")},
        {"42", QT_TRANSLATE_NOOP("Csi", "Process Heating, Cooling, and Drying Equipment")},
        {"43", QT_TRANSLATE_NOOP("Csi", "Process Gas and Liquid Handling, Purification, and Storage Equipment")},
        {"44", QT_TRANSLATE_NOOP("Csi", "Pollution and Waste Control Equipment")},
        {"45", QT_TRANSLATE_NOOP("Csi", "Industry-Specific Manufacturing Equipment")},
        {"46", QT_TRANSLATE_NOOP("Csi", "Water and Wastewater Equipment")},
        {"48", QT_TRANSLATE_NOOP("Csi", "Electrical Power Generation")},
    };
    return map;
}
}

QString divisionName(const QString &division) {
    if (division.isEmpty())
        return QCoreApplication::translate("Csi", "Unassigned");
    if (const char *name = divisions().value(division))
        return QCoreApplication::translate("Csi", name);
    return QCoreApplication::translate("Csi", "Division %1").arg(division);
}

QString divisionTitle(const QString &division) {
    return division.isEmpty() ? divisionName(division) : division + " " + divisionName(division);
}

QList<QString> divisionNumbers() { return divisions().keys(); }
