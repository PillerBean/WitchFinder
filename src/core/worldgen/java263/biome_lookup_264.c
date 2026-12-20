/* Exact Minecraft 26.4 overworld RTree lookup (cubiomes 64-bit node encoding).
 *
 * Layout of the tree data (biome_tree_264_exact.h):
 *   - node: low 6 bytes = parameter index (temperature,humidity,continentalness,
 *     erosion,depth,weirdness); high 2 bytes = 0xFF00|biome (leaf) or the index
 *     of the first child (internal).
 *   - children of node `idx` at walk depth `d`: inner, inner+step, inner+2*step ...
 *     where step = btree264x_steps[d]; the do/while level-skip is identical to
 *     cubiomes' get_resulting_node and is needed for the 14-leaf tail subtree.
 *   - order=19, steps={7240,381,20,1,0}, 8019 nodes, 7595 leaves, 107 params.
 *
 * Distance is Climate.Parameter.distance for 26.4 (MC-262252 adds +1 to above):
 *   above = target - max + 1; below = min - target; d = above>0 ? above : max(below,0)
 */
#include "biome_lookup_264.h"
#include "biome_tree_264_exact.h"
#include "biome264_names.h"

#include <stdlib.h>

#define BIOME264_ORDER  ((int)btree264x_order)
#define BIOME264_NODES  ((int)(sizeof(btree264x_nodes) / sizeof(btree264x_nodes[0])))
#define BIOME264_PARAMS ((int)(sizeof(btree264x_param) / sizeof(btree264x_param[0])))
#define BIOME264_LEVELS ((int)(sizeof(btree264x_steps) / sizeof(btree264x_steps[0])))

static uint64_t biome264_np_dist(const uint64_t np[6], int idx)
{
    uint64_t ds = 0;
    uint64_t node = btree264x_nodes[idx];
    int i;

    for (i = 0; i < 6; i++) {
        int k = (int)((node >> (8 * i)) & 0xFFu);
        int64_t t = (int64_t)np[i];
        int64_t mn = (int64_t)btree264x_param[k][0];
        int64_t mx = (int64_t)btree264x_param[k][1];
        int64_t a = t - mx + 1; /* MC-262252: 26.4 only */
        int64_t b = mn - t;
        int64_t d = a > 0 ? a : (b > 0 ? b : 0);
        ds += (uint64_t)(d * d);
    }
    return ds;
}

/* Exact translation of Climate.RTree.SubTree.search / the cubiomes
 * get_resulting_node walk (26.4: MC-262252 +1 on above). */
static int biome264_resulting_node(const uint64_t np[6], int idx, int alt,
                                  uint64_t ds, int depth)
{
    int d = depth;
    uint32_t step;
    uint64_t node;
    uint32_t inner;
    int leaf;
    int i;

    if (d < 0 || d >= BIOME264_LEVELS) return idx;
    if (btree264x_steps[d] == 0) return idx;

    /* do { step = steps[d]; d++; } while (idx + step >= len); */
    for (;;) {
        if (d >= BIOME264_LEVELS) return idx;
        step = btree264x_steps[d];
        d++;
        if (idx + (int)step < BIOME264_NODES) break;
    }
    if (step == 0) return idx; /* not reached for this tree */

    node = btree264x_nodes[idx];
    inner = (uint32_t)(node >> 48);
    leaf = alt;

    for (i = 0; i < BIOME264_ORDER; i++) {
        if (inner >= (uint32_t)BIOME264_NODES) break; /* not reached in 26.4 tree */
        {
            uint64_t ds_inner = biome264_np_dist(np, (int)inner);
            if (ds_inner < ds) {
                int leaf2 = biome264_resulting_node(np, (int)inner, leaf, ds, d);
                uint64_t ds_leaf2 = (inner == (uint32_t)leaf2)
                                        ? ds_inner
                                        : biome264_np_dist(np, leaf2);
                if (ds_leaf2 < ds) {
                    ds = ds_leaf2;
                    leaf = leaf2;
                }
            }
        }
        inner += step;
        if (inner >= (uint32_t)BIOME264_NODES) break;
    }
    return leaf;
}

int biome264_lookup_u64(const uint64_t np[6])
{
    int idx = biome264_resulting_node(np, 0, 0, ~(uint64_t)0, 0);
    return (int)((btree264x_nodes[idx] >> 48) & 0xFFu);
}

int biome264_lookup(const int64_t np[6])
{
    uint64_t u[6];
    int i;
    for (i = 0; i < 6; i++) u[i] = (uint64_t)np[i];
    return biome264_lookup_u64(u);
}

const char *biome264_biome_name(int biome_id)
{
    size_t i;
    for (i = 0; i < sizeof(biome264_names) / sizeof(biome264_names[0]); i++) {
        if (biome264_names[i].id == biome_id) return biome264_names[i].name;
    }
    return "unknown";
}

int biome264_is_swamp(int biome_id)
{
    return biome_id == BIOME264_BIOME_SWAMP;
}

int biome264_tree_order(void)    { return BIOME264_ORDER; }
int biome264_tree_node_count(void) { return BIOME264_NODES; }
int biome264_tree_param_count(void) { return BIOME264_PARAMS; }

int biome264_tree_leaf_count(void)
{
    int i, n = 0;
    for (i = 0; i < BIOME264_NODES; i++) {
        if ((btree264x_nodes[i] >> 56) == 0xFFu) n++;
    }
    return n;
}

int biome264_tree_steps(int depth)
{
    if (depth < 0 || depth >= BIOME264_LEVELS) return -1;
    return (int)btree264x_steps[depth];
}

int biome264_validate_tree(void)
{
    int problems = 0;
    int i;
    unsigned char *seen;
    int *stack_idx;
    int *stack_depth;
    int sp = 0, visited = 0, leaves = 0;

    if (BIOME264_ORDER != 19 || BIOME264_NODES != 8019 ||
        BIOME264_PARAMS != 107 || BIOME264_LEVELS != 5) problems++;
    if (btree264x_steps[0] != 7240 || btree264x_steps[1] != 381 ||
        btree264x_steps[2] != 20 || btree264x_steps[3] != 1 ||
        btree264x_steps[4] != 0) problems++;
    if (biome264_tree_leaf_count() != 7595) problems++;

    for (i = 0; i < BIOME264_NODES; i++) {
        uint64_t node = btree264x_nodes[i];
        int k;
        for (k = 0; k < 6; k++) {
            if ((int)((node >> (8 * k)) & 0xFFu) >= BIOME264_PARAMS) problems++;
        }
        if ((node >> 56) != 0xFFu) {
            if ((uint32_t)(node >> 48) >= (uint32_t)BIOME264_NODES) problems++;
        }
    }

    seen = (unsigned char *)calloc((size_t)BIOME264_NODES, sizeof(unsigned char));
    stack_idx = (int *)malloc(sizeof(int) * (size_t)BIOME264_NODES);
    stack_depth = (int *)malloc(sizeof(int) * (size_t)BIOME264_NODES);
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
        if (idx < 0 || idx >= BIOME264_NODES || seen[idx]) { problems++; continue; }
        seen[idx] = 1;
        visited++;
        node = btree264x_nodes[idx];

        if (depth >= BIOME264_LEVELS) { problems++; continue; }
        if (btree264x_steps[depth] == 0) {
            if ((node >> 56) == 0xFFu) leaves++;
            else problems++;
            continue;
        }
        if ((node >> 56) == 0xFFu) { problems++; continue; }

        d = depth;
        for (;;) {
            if (d >= BIOME264_LEVELS) { problems++; step = 0; break; }
            step = btree264x_steps[d];
            d++;
            if (idx + (int)step < BIOME264_NODES) break;
        }
        if (step == 0) { problems++; continue; }

        inner = (uint32_t)(node >> 48);
        for (i = 0; i < BIOME264_ORDER; i++) {
            if (inner >= (uint32_t)BIOME264_NODES) break;
            if (sp >= BIOME264_NODES) { problems++; break; }
            stack_idx[sp] = (int)inner;
            stack_depth[sp] = d;
            sp++;
            nchild++;
            inner += step;
            if (inner >= (uint32_t)BIOME264_NODES) break;
        }
        if (nchild == 0) problems++;
    }
    if (visited != BIOME264_NODES) problems++;
    if (leaves != 7595) problems++;

    free(seen);
    free(stack_idx);
    free(stack_depth);
    return problems;
}
