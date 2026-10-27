#pragma once

#include <QString>
#include <QStringList>

// Commands that work on an estimate or the price book without a window, for
// scripts and coding agents. Each takes --json, prints errors on stderr, and
// exits 0 or 1.
bool isCliCommand(const char *argument);
int runCli(const QStringList &arguments);
