/* Exact Minecraft 26.2 overworld RTree lookup (cubiomes 64-bit node encoding).
 *
 * Layout of the tree data (biome_tree_262_exact.h):
 *   - node: low 6 bytes = parameter index (temperature,humidity,continentalness,
 *     erosion,depth,weirdness); high 2 bytes = 0xFF00|biome (leaf) or the index
 *     of the first child (internal).
 *   - children of node `idx` at walk depth `d`: inner, inner+step, inner+2*step ...
 *     where step = btree262x_steps[d]; the do/while level-skip is identical to
 *     cubiomes' get_resulting_node and is needed for the 4-leaf tail subtree.
 *   - order=6, steps={1555,259,43,7,1,0}, 9113 nodes, 7594 leaves, 143 params.
 *   - This is the real 26.2 tree dumped from client-26.2.jar; cubiomes
 *     btree262.h has only 7557 leaves and is NOT query-identical.
 *
 * Distance is Climate.Parameter.distance for 26.2:
 *   above = target - max; below = min - target; d = above>0 ? above : max(below,0)
 * with NO +1: MC-262252's fix belongs to 26.4 only (cubiomes adds +1 when
 * bt->mc >= MC_26_4).  Adding it here changes results.
 */
#include "biome_lookup_262.h"
#include "biome_tree_262_exact.h"
#include "biome263_names.h"

#include <stdlib.h>

#define BIOME262_ORDER  ((int)btree262x_order)
#define BIOME262_NODES  ((int)(sizeof(btree262x_nodes) / sizeof(btree262x_nodes[0])))
#define BIOME262_PARAMS ((int)(sizeof(btree262x_param) / sizeof(btree262x_param[0])))
#define BIOME262_LEVELS ((int)(sizeof(btree262x_steps) / sizeof(btree262x_steps[0])))

static uint64_t biome262_np_dist(const uint64_t np[6], int idx)
{
    uint64_t ds = 0;
    uint64_t node = btree262x_nodes[idx];
    int i;

    for (i = 0; i < 6; i++) {
        int k = (int)((node >> (8 * i)) & 0xFFu);
        int64_t t = (int64_t)np[i];
        int64_t mn = (int64_t)btree262x_param[k][0];
        int64_t mx = (int64_t)btree262x_param[k][1];
        int64_t a = t - mx;
        int64_t b = mn - t;
        int64_t d = a > 0 ? a : (b > 0 ? b : 0);
        ds += (uint64_t)(d * d);
    }
    return ds;
}

/* Exact translation of Climate.RTree.SubTree.search / the cubiomes
 * get_resulting_node walk (26.3: no MC-262252 +1). */
static int biome262_resulting_node(const uint64_t np[6], int idx, int alt,
                                  uint64_t ds, int depth)
{
    int d = depth;
    uint32_t step;
    uint64_t node;
    uint32_t inner;
    int leaf;
    int i;

    if (d < 0 || d >= BIOME262_LEVELS) return idx;
    if (btree262x_steps[d] == 0) return idx;

    /* do { step = steps[d]; d++; } while (idx + step >= len); */
    for (;;) {
        if (d >= BIOME262_LEVELS) return idx;
        step = btree262x_steps[d];
        d++;
        if (idx + (int)step < BIOME262_NODES) break;
    }
    if (step == 0) return idx; /* not reached for this tree */

    node = btree262x_nodes[idx];
    inner = (uint32_t)(node >> 48);
    leaf = alt;

    for (i = 0; i < BIOME262_ORDER; i++) {
        if (inner >= (uint32_t)BIOME262_NODES) break; /* not reached in 26.2 tree */
        {
            uint64_t ds_inner = biome262_np_dist(np, (int)inner);
            if (ds_inner < ds) {
                int leaf2 = biome262_resulting_node(np, (int)inner, leaf, ds, d);
                uint64_t ds_leaf2 = (inner == (uint32_t)leaf2)
                                        ? ds_inner
                                        : biome262_np_dist(np, leaf2);
                if (ds_leaf2 < ds) {
                    ds = ds_leaf2;
                    leaf = leaf2;
                }
            }
        }
        inner += step;
        if (inner >= (uint32_t)BIOME262_NODES) break;
    }
    return leaf;
}

int biome262_lookup_u64(const uint64_t np[6])
{
    int idx = biome262_resulting_node(np, 0, 0, ~(uint64_t)0, 0);
    return (int)((btree262x_nodes[idx] >> 48) & 0xFFu);
}

int biome262_lookup(const int64_t np[6])
{
    uint64_t u[6];
    int i;
    for (i = 0; i < 6; i++) u[i] = (uint64_t)np[i];
    return biome262_lookup_u64(u);
}

const char *biome262_biome_name(int biome_id)
{
    size_t i;
    for (i = 0; i < sizeof(biome263_names) / sizeof(biome263_names[0]); i++) {
        if (biome263_names[i].id == biome_id) return biome263_names[i].name;
    }
    return "unknown";
}

int biome262_is_swamp(int biome_id)
{
    return biome_id == BIOME262_BIOME_SWAMP;
}

int biome262_tree_order(void)    { return BIOME262_ORDER; }
int biome262_tree_node_count(void) { return BIOME262_NODES; }
int biome262_tree_param_count(void) { return BIOME262_PARAMS; }

int biome262_tree_leaf_count(void)
{
    int i, n = 0;
    for (i = 0; i < BIOME262_NODES; i++) {
        if ((btree262x_nodes[i] >> 56) == 0xFFu) n++;
    }
    return n;
}

int biome262_tree_steps(int depth)
{
    if (depth < 0 || depth >= BIOME262_LEVELS) return -1;
    return (int)btree262x_steps[depth];
}

int biome262_validate_tree(void)
{
    int problems = 0;
    int i;
    unsigned char *seen;
    int *stack_idx;
    int *stack_depth;
    int sp = 0, visited = 0, leaves = 0;

    if (BIOME262_ORDER != 6 || BIOME262_NODES != 9113 ||
        BIOME262_PARAMS != 143 || BIOME262_LEVELS != 6) problems++;
    if (btree262x_steps[0] != 1555 || btree262x_steps[1] != 259 ||
        btree262x_steps[2] != 43 || btree262x_steps[3] != 7 ||
        btree262x_steps[4] != 1 || btree262x_steps[5] != 0) problems++;
    if (biome262_tree_leaf_count() != 7594) problems++;

    for (i = 0; i < BIOME262_NODES; i++) {
        uint64_t node = btree262x_nodes[i];
        int k;
        for (k = 0; k < 6; k++) {
            if ((int)((node >> (8 * k)) & 0xFFu) >= BIOME262_PARAMS) problems++;
        }
        if ((node >> 56) != 0xFFu) {
            if ((uint32_t)(node >> 48) >= (uint32_t)BIOME262_NODES) problems++;
        }
    }

    seen = (unsigned char *)calloc((size_t)BIOME262_NODES, sizeof(unsigned char));
    stack_idx = (int *)malloc(sizeof(int) * (size_t)BIOME262_NODES);
    stack_depth = (int *)malloc(sizeof(int) * (size_t)BIOME262_NODES);
    if (seen == NULL || stack_idx == NULL || stack_depth == NULL) {
        free(seen); free(stack_idx); free(stack_depth);
        return problems + 1;
    }

    stack_idx[sp] = 0;
    stack_depth[sp] = 0;
    sp++;
    while (sp > 0) {
        int idx, depth, d, nchild = 0;
        uint32_t step = 0;
        uint64_t node;
        uint32_t inner;

        sp--;
        idx = stack_idx[sp];
        depth = stack_depth[sp];
        if (idx < 0 || idx >= BIOME262_NODES || seen[idx]) { problems++; continue; }
        seen[idx] = 1;
        visited++;
        node = btree262x_nodes[idx];

        if (depth >= BIOME262_LEVELS) { problems++; continue; }
        if (btree262x_steps[depth] == 0) {
            if ((node >> 56) == 0xFFu) leaves++;
            else problems++;
            continue;
        }
        if ((node >> 56) == 0xFFu) { problems++; continue; }

        d = depth;
        for (;;) {
            if (d >= BIOME262_LEVELS) { problems++; step = 0; break; }
            step = btree262x_steps[d];
            d++;
            if (idx + (int)step < BIOME262_NODES) break;
        }
        if (step == 0) { problems++; continue; }

        inner = (uint32_t)(node >> 48);
        for (i = 0; i < BIOME262_ORDER; i++) {
            if (inner >= (uint32_t)BIOME262_NODES) break;
            if (sp >= BIOME262_NODES) { problems++; break; }
            stack_idx[sp] = (int)inner;
            stack_depth[sp] = d;
            sp++;
            nchild++;
            inner += step;
            if (inner >= (uint32_t)BIOME262_NODES) break;
        }
        if (nchild == 0) problems++;
    }
    if (visited != BIOME262_NODES) problems++;
    if (leaves != 7594) problems++;

    free(seen);
    free(stack_idx);
    free(stack_depth);
    return problems;
}
