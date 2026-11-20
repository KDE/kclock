#! /bin/sh

# SPDX-FileCopyrightText: 2026 Mint <5602mint@gmail.com>
# SPDX-License-Identifier: GPL-2.0-or-later

$XGETTEXT `find . -name \*.cpp -o -name \*.h -o -name \*.qml` -o $podir/plasma_applet_org.kde.plasma.kclock_1x2.pot
