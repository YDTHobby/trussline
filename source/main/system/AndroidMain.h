/*
    This source file is part of Trussline, a fork of Rigs of Rods.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.

    Trussline is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with Trussline. If not, see <http://www.gnu.org/licenses/>.
*/

/// @file
/// @brief Access to the Android activity from platform-neutral code.
///
/// Deliberately narrow. Everything the rest of the game needs from the Android
/// host goes through these few functions, so the coupling stays visible and
/// greppable instead of spreading as #ifdefs.

#pragma once

#ifdef __ANDROID__

struct ANativeWindow;
struct android_app;

namespace RoR {

/// The surface OGRE's Vulkan RenderSystem builds its swapchain from.
/// NULL between APP_CMD_TERM_WINDOW and the next APP_CMD_INIT_WINDOW, so
/// callers must handle that rather than caching it.
ANativeWindow* AndroidGetNativeWindow();

/// The GameActivity app state, for code that needs the asset manager or the
/// activity itself.
android_app* AndroidGetApp();

/// Drain pending activity events. Must be called regularly from the render
/// loop or the activity will ANR.
/// @param timeout_ms 0 to poll, -1 to block until an event arrives.
void AndroidPumpEvents(int timeout_ms);

/// Send stdout and stderr to logcat. Without this, anything printed before
/// OGRE's log exists - assertions, third-party library complaints, early
/// startup failures - is discarded by the platform with no trace.
void AndroidRedirectStdioToLogcat();

} // namespace RoR

#endif // __ANDROID__
