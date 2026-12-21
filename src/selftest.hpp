/*
ClipBoard Dock for OBS Studio
Copyright (C) 2026 Keystar
SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

class ClipboardDock;

// Test-only, see selftest.cpp. Compiled only with ENABLE_SELFTEST.
struct SelfTest {
	static void run(ClipboardDock *dock);
};

void selftest_start(ClipboardDock *dock);
void selftest_stop();
