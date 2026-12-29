#pragma once

#include <QStringList>

// The commands that need no window, for scripts and agents.
namespace Cli {
// Whether these arguments ask for one of them, rather than for the window.
bool wants(const QStringList &arguments);
int run(const QStringList &arguments);
} // namespace Cli
