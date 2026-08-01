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
/// @brief Android entry point. GameActivity calls android_main(); we defer to main().
///
/// There is no executable on Android. The OS starts a Java Activity whose
/// process dlopen()s libRoR.so, and GameActivity then calls android_main() on a
/// dedicated thread. Blocking in here is fine and expected - it is not the UI
/// thread - which is what lets RoR's existing main() run unchanged.
///
/// Keeping one startup sequence for both platforms is deliberate. The whole
/// value of the desktop reference build is that Android behaviour can be
/// compared against it, and a forked startup path would let the two drift in
/// exactly the place that is hardest to debug.

#ifdef __ANDROID__

#include "AndroidMain.h"

#include <android/log.h>
#include <android/native_window.h>

#ifdef ROR_HAVE_GAME_ACTIVITY
#    include <game-activity/native_app_glue/android_native_app_glue.h>
#endif

#include <cstdio>
#include <thread>
#include <unistd.h>

extern "C" int main(int argc, char* argv[]);

namespace {

ANativeWindow* g_native_window = nullptr;

#ifdef ROR_HAVE_GAME_ACTIVITY
android_app* g_app = nullptr;
bool         g_window_ready = false;
#endif

#ifdef ROR_HAVE_GAME_ACTIVITY
void HandleAppCmd(android_app* app, int32_t cmd)
{
    switch (cmd)
    {
    case APP_CMD_INIT_WINDOW:
        // The ANativeWindow only exists between INIT_WINDOW and TERM_WINDOW.
        // OGRE's Vulkan RenderSystem builds its surface from it
        // (VkAndroidSurfaceCreateInfoKHR over ANativeWindow*), so nothing
        // graphical may happen before this point.
        g_native_window = app->window;
        g_window_ready = (app->window != nullptr);
        __android_log_print(ANDROID_LOG_INFO, "Trussline",
                            "APP_CMD_INIT_WINDOW (window=%p)", (void*)app->window);
        break;

    case APP_CMD_TERM_WINDOW:
        // TODO(Phase 2.3): release the Vulkan surface here and recreate it on
        // the next INIT_WINDOW. Until that is wired up, a pause/resume cycle
        // will not survive - which is precisely one of Phase 2.3's exit
        // criteria, so this must not be forgotten.
        g_native_window = nullptr;
        g_window_ready = false;
        __android_log_print(ANDROID_LOG_WARN, "Trussline",
                            "APP_CMD_TERM_WINDOW - surface teardown not implemented yet");
        break;

    default:
        break;
    }
}

/// Drain pending events. Called both while waiting for the window and, later,
/// from the render loop.
///
/// Note the timeout is evaluated *inside* the call rather than hoisted into a
/// variable. Spike A lost time to exactly that: caching the timeout meant the
/// looper never woke for new events and zero frames were drawn.
void PumpEvents(int timeout_ms)
{
    int events = 0;
    android_poll_source* source = nullptr;
    while (ALooper_pollOnce(timeout_ms, nullptr, &events, (void**)&source) >= 0)
    {
        if (source != nullptr)
        {
            source->process(g_app, source);
        }
        if (g_app->destroyRequested != 0)
        {
            return;
        }
        timeout_ms = 0; // drain the rest without blocking again
    }
}
#endif // ROR_HAVE_GAME_ACTIVITY

} // namespace

namespace RoR {

void AndroidRedirectStdioToLogcat()
{
    static bool s_started = false;
    if (s_started)
        return;

    static int  s_pipe[2];
    if (pipe(s_pipe) != 0)
        return;

    // Line-buffer stdout so messages reach logcat promptly rather than only
    // when a 4 KB buffer happens to fill.
    setvbuf(stdout, nullptr, _IOLBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    dup2(s_pipe[1], STDOUT_FILENO);
    dup2(s_pipe[1], STDERR_FILENO);

    std::thread([]() {
        char line[512];
        ssize_t n;
        while ((n = read(s_pipe[0], line, sizeof(line) - 1)) > 0)
        {
            if (line[n - 1] == '\n')
                --n;
            line[n] = '\0';
            __android_log_write(ANDROID_LOG_INFO, "Trussline/stdio", line);
        }
    }).detach();

    s_started = true;
}

ANativeWindow* AndroidGetNativeWindow()
{
    // Tracked separately from android_app so this stays available even in a
    // build without GameActivity - AppContext needs it to create the render
    // window, and gating it on the entry point would be a link error in a
    // configuration that is otherwise perfectly buildable.
    return g_native_window;
}

android_app* AndroidGetApp()
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    return g_app;
#else
    return nullptr;
#endif
}

void AndroidPumpEvents(int timeout_ms)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    if (g_app != nullptr)
    {
        PumpEvents(timeout_ms);
    }
#else
    (void)timeout_ms;
#endif
}

} // namespace RoR

#ifdef ROR_HAVE_GAME_ACTIVITY
extern "C" void android_main(android_app* app)
{
    g_app = app;
    app->onAppCmd = HandleAppCmd;

    __android_log_print(ANDROID_LOG_INFO, "Trussline",
                        "android_main entered; waiting for surface");

    // Block until the surface exists. Starting OGRE before this means creating
    // a Vulkan swapchain against a null ANativeWindow.
    while (!g_window_ready && app->destroyRequested == 0)
    {
        PumpEvents(/*timeout_ms:*/-1); // -1 = wait indefinitely for the next event
    }

    if (app->destroyRequested != 0)
    {
        __android_log_print(ANDROID_LOG_INFO, "Trussline",
                            "destroy requested before the surface appeared; exiting");
        return;
    }

    // Route stdout/stderr into logcat. RoR logs through OGRE's LogManager to a
    // file, but anything that reaches the standard streams - assertions, third
    // party libraries, early failures before the log exists - would otherwise
    // vanish silently on Android.
    RoR::AndroidRedirectStdioToLogcat();

    char  arg0[] = "RoR";
    char* argv[] = { arg0, nullptr };
    const int rc = main(1, argv);

    __android_log_print(ANDROID_LOG_INFO, "Trussline", "main() returned %d", rc);
}
#endif // ROR_HAVE_GAME_ACTIVITY

#endif // __ANDROID__
