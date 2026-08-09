// Link probe: references the production force loop so the linker pulls
// ActorForcesEuler.o and enumerates every symbol it still needs. While the
// probe fails to link, its error list IS the remaining ROADMAP 1.2 Step 3
// inventory; when it links, the replacement phase can begin.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#define TL_SOLVER_STANDALONE 1
#include "SimData.h"

#include <cstdio>

// External-linkage free function defined inside ActorForcesEuler.cpp (at
// global scope; that file only `using`s RoR). Referencing it drags the whole
// object file into the link.
bool TestNodeEventBoxCollision(const RoR::node_t& node, RoR::collision_box_t* cbox);

int main()
{
    RoR::node_t node(0);
    RoR::collision_box_t box;
    // The harness world has no event boxes, so the production code must come
    // back 'false' through the TerrainIsInsideEventBox adapter.
    const bool inside = TestNodeEventBoxCollision(node, &box);
    if (inside)
    {
        return 1;
    }
    std::printf("forces-euler link probe: PASS (production force loop linked; adapter answered)\n");
    return 0;
}
