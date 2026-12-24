// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flags that print something and exit, on a machine with no display.
//
// Qt aborts without a display before it has read a single flag. `climat
// --version` over ssh is where a bug report often starts, and the settings
// window of the GNOME extension reads `climat-widget --list`. Neither needs a
// window, so both run on a QCoreApplication.

#ifndef CLIMAT_CONSOLEFLAGS_H
#define CLIMAT_CONSOLEFLAGS_H

#include <QByteArrayView>

#include <algorithm>
#include <initializer_list>

namespace climat {

// Whether one of `flags` was given.
inline bool onlyPrints(int argc, char *argv[], std::initializer_list<QByteArrayView> flags)
{
    if (argc < 2)
        return false;

    return std::any_of(argv + 1, argv + argc, [&](const char *argument) {
        return std::find(flags.begin(), flags.end(), QByteArrayView(argument)) != flags.end();
    });
}

} // namespace climat

#endif // CLIMAT_CONSOLEFLAGS_H
