// Compiles the PRODUCTION Actor.h without any OGRE headers on the include
// path (TL_SOLVER_STANDALONE). Follows simdata_standalone_test: a
// compile/link/layout proof, not a behavior test - Actor's member functions
// live application-side and are not linked here.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#define TL_SOLVER_STANDALONE 1
#include "Actor.h"

#include <cstdio>

using namespace RoR;

int main()
{
    // Actor is only sized, never constructed: its constructor, like the rest
    // of its member functions, is application code.
    std::printf("Actor standalone: PASS (Actor=%u bytes, node_t=%u, beam_t=%u)\n",
                static_cast<unsigned>(sizeof(Actor)),
                static_cast<unsigned>(sizeof(node_t)),
                static_cast<unsigned>(sizeof(beam_t)));
    return 0;
}
