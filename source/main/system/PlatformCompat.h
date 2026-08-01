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
/// @brief Desktop-only OGRE pieces, declared for Android so shared code compiles.
///
/// This is a *compile* seam, not a port. Everything here exists so that code
/// shared between desktop and Android keeps building unchanged; the Android
/// behaviour arrives later and elsewhere. Keep it small - anything that grows
/// real logic belongs in a proper abstraction, not in a compatibility header.

#pragma once

#ifndef __ANDROID__
#    include <Bites/OgreWindowEventUtilities.h>
#else

#    include <OgreRenderWindow.h>

/// OgreBites is OGRE's desktop sample framework, and the Android OGRE build
/// omits the component entirely (OGRE_BUILD_COMPONENT_BITES=OFF). RoR uses
/// exactly two things from it: WindowEventListener as a base class for
/// AppContext, and WindowEventUtilities::messagePump() in the main loop.
///
/// Both are host-window-system concepts. On Android there is no message queue
/// to pump and no window to move or close - the activity lifecycle delivers
/// those events through GameActivity instead, and wiring that up is Phase 3
/// work. Until then these no-op declarations keep the shared code compiling
/// without scattering #ifdefs through AppContext and the main loop.
namespace OgreBites {

/// Same shape as OgreBites::WindowEventListener. Nothing calls these on
/// Android yet; GameActivity callbacks will forward into them in Phase 3.
class WindowEventListener
{
public:
    virtual ~WindowEventListener() {}
    virtual void windowMoved(Ogre::RenderWindow* rw) { (void)rw; }
    virtual void windowResized(Ogre::RenderWindow* rw) { (void)rw; }
    virtual bool windowClosing(Ogre::RenderWindow* rw) { (void)rw; return true; }
    virtual void windowClosed(Ogre::RenderWindow* rw) { (void)rw; }
    virtual void windowFocusChange(Ogre::RenderWindow* rw) { (void)rw; }
};

struct WindowEventUtilities
{
    /// No-op. Android's event loop is owned by GameActivity; there is no host
    /// message queue for the game to drain.
    static void messagePump() {}

    static void _addRenderWindow(Ogre::RenderWindow* rw) { (void)rw; }
    static void addWindowEventListener(Ogre::RenderWindow* rw, WindowEventListener* l) { (void)rw; (void)l; }
    static void removeWindowEventListener(Ogre::RenderWindow* rw, WindowEventListener* l) { (void)rw; (void)l; }
};

} // namespace OgreBites

#endif // __ANDROID__
