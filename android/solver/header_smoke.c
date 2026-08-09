/* Verifies that the public solver boundary is valid C, not merely C++. */
#include "trussline_solver.h"

int main(void)
{
    tl_result result = TL_OK;
    tl_world* world = tl_world_create(NULL, &result);
    if (world == NULL || result != TL_OK)
        return 1;
    tl_world_destroy(world);
    return 0;
}
