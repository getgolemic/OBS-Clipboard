/*
ClipBoard Dock for OBS Studio
Copyright (C) 2026 Keystar
SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

class ClipboardDock;
class QDockWidget;
class QMainWindow;

// Test-only, see selftest.cpp. Compiled only with ENABLE_SELFTEST.
struct SelfTest {
	static void run(ClipboardDock *dock);
	static void prompter(ClipboardDock *dock, QDockWidget *dw, QMainWindow *main);
};

void selftest_start(ClipboardDock *dock);
void selftest_stop();
