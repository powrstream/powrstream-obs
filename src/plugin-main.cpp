/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#include "dock.hpp"
#include "http.hpp"

#include <QMainWindow>

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")
OBS_MODULE_AUTHOR("Powrstream")

static PowrstreamDock *dock = nullptr;

static void removeDock()
{
	if (!dock)
		return;
	// The dock's code lives in this module: remove it (OBS deletes the widget) while the window still exists,
	// before OBS unloads the module, or a late window event calls into unloaded code.
	dock = nullptr;
	obs_frontend_remove_dock("powrstream");
}

static void onEvent(enum obs_frontend_event event, void *)
{
	if (dock)
		dock->frontendEvent(event);
	if (event == OBS_FRONTEND_EVENT_EXIT)
		removeDock();
}

const char *obs_module_name(void)
{
	return "Powrstream for OBS";
}

const char *obs_module_description(void)
{
	return "Go live everywhere with Powrstream: sign in, choose a channel, and stream.";
}

bool obs_module_load(void)
{
	httpStart();
	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	dock = new PowrstreamDock(main);
	if (!obs_frontend_add_dock_by_id("powrstream", obs_module_text("Powrstream"), dock)) {
		obs_log(LOG_WARNING, "could not add the Powrstream dock");
		delete dock;
		dock = nullptr;
		return false;
	}
	obs_frontend_add_event_callback(onEvent, nullptr);
	obs_log(LOG_INFO, "loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(onEvent, nullptr);
	removeDock();
	httpStop();
	obs_log(LOG_INFO, "unloaded");
}
