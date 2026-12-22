/*
ClipBoard Dock for OBS Studio
Copyright (C) 2026 Keystar

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include <QMainWindow>
#include <QPointer>

#include "clipboard-dock.hpp"
#ifdef CLIPBOARD_SELFTEST
#include "selftest.hpp"
#endif

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

static const char *DOCK_ID = "clipboard-dock";
static QPointer<ClipboardDock> dock;

static void on_frontend_event(enum obs_frontend_event event, void *)
{
	if (event != OBS_FRONTEND_EVENT_EXIT)
		return;
	// Save before OBS tears the UI down, so nothing typed is lost.
	if (dock) {
		dock->save();
		dock->unregisterHotkeys();
	}
	// Unhook here: by the time modules unload, the frontend API is already
	// gone and removing the callback then only logs a warning.
	obs_frontend_remove_event_callback(on_frontend_event, nullptr);
#ifdef CLIPBOARD_SELFTEST
	selftest_stop();
#endif
}

const char *obs_module_name(void)
{
	return obs_module_text("ClipboardDock.Title");
}

const char *obs_module_description(void)
{
	return obs_module_text("ClipboardDock.Description");
}

bool obs_module_load(void)
{
	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main) {
		obs_log(LOG_ERROR, "no OBS main window, dock not created");
		return false;
	}

	auto *widget = new ClipboardDock(main);
	// OBS wraps the widget in a dock: it gets resizing, floating, pinning,
	// the Docks menu entry and layout saving for free, like built-in docks.
	if (!obs_frontend_add_dock_by_id(DOCK_ID, obs_module_text("ClipboardDock.Title"), widget)) {
		obs_log(LOG_ERROR, "could not add the dock (id already in use?)");
		delete widget;
		return false;
	}
	dock = widget;

	obs_frontend_add_event_callback(on_frontend_event, nullptr);
#ifdef CLIPBOARD_SELFTEST
	selftest_start(widget);
#endif
	obs_log(LOG_INFO, "plugin loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_log(LOG_INFO, "plugin unloaded");
}
