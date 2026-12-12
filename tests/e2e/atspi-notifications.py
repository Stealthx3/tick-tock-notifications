#!/usr/bin/env python3
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# AT-SPI check of the notification surfaces (plan task 7.1, docs/accessibility.md):
# a notification arrives and is announced (object:announcement); its pill has
# the app and title as its name and the text as its description; with recall
# open, the Clear all and Do not disturb buttons have a role and a name.
#   atspi-notifications.py --send CMD --recall CMD
# With --walk, nothing is sent: the tree as it is must hold each --button NAME
# (a button so named) and each --described NAME=TEXT (an item whose name
# holds NAME has TEXT in its description).
# Prints "ok ..." / "FAIL ..." lines and "RESULT pass|fail".
import argparse
import subprocess
import sys
import time

import gi
gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib

p = argparse.ArgumentParser()
p.add_argument("--app", default="tick-tock-notifications")
p.add_argument("--send")
p.add_argument("--recall")
p.add_argument("--walk", action="store_true")
p.add_argument("--button", action="append", default=[])
p.add_argument("--described", action="append", default=[])
a = p.parse_args()
if not a.walk and not (a.send and a.recall):
    p.error("--send and --recall, or --walk")
fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)


heard = []
listener = Atspi.EventListener.new(lambda e: heard.append(e.any_data if isinstance(e.any_data, str) else ""))
listener.register("object:announcement")


def pump(seconds):
    end = time.time() + seconds
    ctx = GLib.MainContext.default()
    while time.time() < end:
        while ctx.iteration(False):
            pass
        time.sleep(0.05)


def nodes():
    out = []

    def walk(n, d):
        try:
            st = n.get_state_set()
            out.append((n.get_role_name(), n.get_name() or "", n.get_description() or "", st.contains(Atspi.StateType.CHECKABLE), n))
            for i in range(n.get_child_count()):
                c = n.get_child_at_index(i)
                if c is not None and d < 14:
                    walk(c, d + 1)
        except GLib.Error:
            pass

    desk = Atspi.get_desktop(0)
    for i in range(desk.get_child_count()):
        app = desk.get_child_at_index(i)
        if app is not None and a.app in (app.get_name() or "").lower():
            walk(app, 0)
    return out


if a.walk:
    pump(1)
    tree = nodes()
    for r, n, d, c, _ in tree:
        print("  ", r, repr(n), repr(d))
    for name in a.button:
        check(any(n == name and r in ("push button", "button") for r, n, d, c, _ in tree), "%s is a button" % name)
    for pair in a.described:
        name, text = pair.split("=", 1)
        check(any((name in n or name in d) and text in d for r, n, d, c, _ in tree), "%s is described with %r" % (name, text))
    print("RESULT", "pass" if not fails else "fail (%d)" % len(fails))
    sys.exit(1 if fails else 0)
pump(1)
subprocess.run(a.send, shell=True, check=False)
pump(2.5)
check(any("Tester: Hello" in h for h in heard), "an arrival is announced: %r" % heard)
tree = nodes()
for r, n, d, c, _ in tree:
    print("  ", r, repr(n), repr(d))
pill = [t for t in tree if t[1] == "Tester: Hello"]
check(len(pill) == 1, "the pill is one item named app and title")
check(bool(pill) and "World text" in pill[0][2], "its description holds the text")
subprocess.run(a.recall, shell=True, check=False)
pump(2)
tree = nodes()
for r, n, d, c, _ in tree:
    print("  ", r, repr(n), repr(d))
btn = {n: (r, c) for r, n, d, c, _ in tree if n in ("Clear all", "Do not disturb")}
check("Clear all" in btn and btn["Clear all"][0] in ("push button", "button"), "Clear all is a button")
check("Do not disturb" in btn and btn["Do not disturb"][1], "Do not disturb is a checkable button")
print("RESULT", "pass" if not fails else "fail (%d)" % len(fails))
sys.exit(1 if fails else 0)
