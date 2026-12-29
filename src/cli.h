#pragma once

#include <QStringList>

namespace Cli {

bool isCliCommand(const QStringList &args);
int run(const QStringList &args);

} // namespace Cli
