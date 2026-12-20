/* Exact legacy Minecraft RTree lookup (btree21wd, cubiomes serialized real table) (cubiomes 64-bit node encoding).
 *
 * Layout of the tree data (../cubiomes_port/tables/btree21wd.h):
 *   - node: low 6 bytes = parameter index (temperature,humidity,continentalness,
 *     erosion,depth,weirdness); high 2 bytes = 0xFF00|biome (leaf) or the index
 *     of the first child (internal).
 *   - children of node `idx` at walk depth `d`: inner, inner+step, inner+2*step ...
 *     where step = btree21wd_steps[d]; the do/while level-skip is identical to
 *     cubiomes' get_resulting_node and is needed only for the 13-leaf tail subtree.
 *   - order=6, steps={1555,259,43,7,1,0}, 9112 nodes, 7593 leaves, 139 params.  Validated vs real NBT biomes (see docs/research/java-versions-oracle-reuse.md).
 *
 * Distance is Climate.Parameter.distance for 1.21.x (no MC-262252 +1):
 *   above = target - max; below = min - target; d = above>0 ? above : max(below,0)
 * No +1: MC-262252 applies to 26.4 only.
 */
#include "biome_lookup_21wd.h"
#include "../cubiomes_port/tables/btree21wd.h"
#include "biome263_names.h"

#include <stdlib.h>

#define BIOME21WD_ORDER  ((int)btree21wd_order)
#define BIOME21WD_NODES  ((int)(sizeof(btree21wd_nodes) / sizeof(btree21wd_nodes[0])))
#define BIOME21WD_PARAMS ((int)(sizeof(btree21wd_param) / sizeof(btree21wd_param[0])))
#define BIOME21WD_LEVELS ((int)(sizeof(btree21wd_steps) / sizeof(btree21wd_steps[0])))

static uint64_t biome21wd_np_dist(const uint64_t np[6], int idx)
{
    uint64_t ds = 0;
    uint64_t node = btree21wd_nodes[idx];
    int i;

    for (i = 0; i < 6; i++) {
        int k = (int)((node >> (8 * i)) & 0xFFu);
        int64_t t = (int64_t)np[i];
        int64_t mn = (int64_t)btree21wd_param[k][0];
        int64_t mx = (int64_t)btree21wd_param[k][1];
        int64_t a = t - mx;
        int64_t b = mn - t;
        int64_t d = a > 0 ? a : (b > 0 ? b : 0);
        ds += (uint64_t)(d * d);
    }
    return ds;
}

/* Exact translation of Climate.RTree.SubTree.search / the cubiomes
 * get_resulting_node walk (26.3: no MC-262252 +1). */
static int biome21wd_resulting_node(const uint64_t np[6], int idx, int alt,
                                  uint64_t ds, int depth)
{
    int d = depth;
    uint32_t step;
    uint64_t node;
    uint32_t inner;
    int leaf;
    int i;

    if (d < 0 || d >= BIOME21WD_LEVELS) return idx;
    if (btree21wd_steps[d] == 0) return idx;

    /* do { step = steps[d]; d++; } while (idx + step >= len); */
    for (;;) {
        if (d >= BIOME21WD_LEVELS) return idx;
        step = btree21wd_steps[d];
        d++;
        if (idx + (int)step < BIOME21WD_NODES) break;
    }
    if (step == 0) return idx; /* not reached for this tree */

    node = btree21wd_nodes[idx];
    inner = (uint32_t)(node >> 48);
    leaf = alt;

    for (i = 0; i < BIOME21WD_ORDER; i++) {
        if (inner >= (uint32_t)BIOME21WD_NODES) break; /* not reached in this tree */
        {
            uint64_t ds_inner = biome21wd_np_dist(np, (int)inner);
            if (ds_inner < ds) {
                int leaf2 = biome21wd_resulting_node(np, (int)inner, leaf, ds, d);
                uint64_t ds_leaf2 = (inner == (uint32_t)leaf2)
                                        ? ds_inner
                                        : biome21wd_np_dist(np, leaf2);
                if (ds_leaf2 < ds) {
                    ds = ds_leaf2;
                    leaf = leaf2;
                }
            }
        }
        inner += step;
        if (inner >= (uint32_t)BIOME21WD_NODES) break;
    }
    return leaf;
}

int biome21wd_lookup_u64(const uint64_t np[6])
{
    int idx = biome21wd_resulting_node(np, 0, 0, ~(uint64_t)0, 0);
    return (int)((btree21wd_nodes[idx] >> 48) & 0xFFu);
}

int biome21wd_lookup(const int64_t np[6])
{
    uint64_t u[6];
    int i;
    for (i = 0; i < 6; i++) u[i] = (uint64_t)np[i];
    return biome21wd_lookup_u64(u);
}

const char *biome21wd_biome_name(int biome_id)
{
    size_t i;
    for (i = 0; i < sizeof(biome263_names) / sizeof(biome263_names[0]); i++) {
        if (biome263_names[i].id == biome_id) return biome263_names[i].name;
    }
    return "unknown";
}

int biome21wd_is_swamp(int biome_id)
{
    return biome_id == BIOME21WD_BIOME_SWAMP;
}

int biome21wd_tree_order(void)    { return BIOME21WD_ORDER; }
int biome21wd_tree_node_count(void) { return BIOME21WD_NODES; }
int biome21wd_tree_param_count(void) { return BIOME21WD_PARAMS; }

int biome21wd_tree_leaf_count(void)
{
    int i, n = 0;
    for (i = 0; i < BIOME21WD_NODES; i++) {
        if ((btree21wd_nodes[i] >> 56) == 0xFFu) n++;
    }
    return n;
}

int biome21wd_tree_steps(int depth)
{
    if (depth < 0 || depth >= BIOME21WD_LEVELS) return -1;
    return (int)btree21wd_steps[depth];
}

int biome21wd_validate_tree(void)
{
    int problems = 0;
    int i;
    unsigned char *seen;
    int *stack_idx;
    int *stack_depth;
    int sp = 0, visited = 0, leaves = 0;

    if (BIOME21WD_ORDER != 6 || BIOME21WD_NODES != 9112 ||
        BIOME21WD_PARAMS != 139 || BIOME21WD_LEVELS != 6) problems++;
    if (btree21wd_steps[0] != 1555 || btree21wd_steps[1] != 259 ||
        btree21wd_steps[2] != 43 || btree21wd_steps[3] != 7 ||
        btree21wd_steps[4] != 1 || btree21wd_steps[5] != 0) problems++;
    if (biome21wd_tree_leaf_count() != 7593) problems++;

    for (i = 0; i < BIOME21WD_NODES; i++) {
        uint64_t node = btree21wd_nodes[i];
        int k;
        for (k = 0; k < 6; k++) {
            if ((int)((node >> (8 * k)) & 0xFFu) >= BIOME21WD_PARAMS) problems++;
        }
        if ((node >> 56) != 0xFFu) {
            if ((uint32_t)(node >> 48) >= (uint32_t)BIOME21WD_NODES) problems++;
        }
    }

    seen = (unsigned char *)calloc((size_t)BIOME21WD_NODES, sizeof(unsigned char));
    stack_idx = (int *)malloc(sizeof(int) * (size_t)BIOME21WD_NODES);
    stack_depth = (int *)malloc(sizeof(int) * (size_t)BIOME21WD_NODES);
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
        if (idx < 0 || idx >= BIOME21WD_NODES || seen[idx]) { problems++; continue; }
        seen[idx] = 1;
        visited++;
        node = btree21wd_nodes[idx];

        if (depth >= BIOME21WD_LEVELS) { problems++; continue; }
        if (btree21wd_steps[depth] == 0) {
            if ((node >> 56) == 0xFFu) leaves++;
            else problems++;
            continue;
        }
        if ((node >> 56) == 0xFFu) { problems++; continue; }

        d = depth;
        for (;;) {
            if (d >= BIOME21WD_LEVELS) { problems++; step = 0; break; }
            step = btree21wd_steps[d];
            d++;
            if (idx + (int)step < BIOME21WD_NODES) break;
        }
        if (step == 0) { problems++; continue; }

        inner = (uint32_t)(node >> 48);
        for (i = 0; i < BIOME21WD_ORDER; i++) {
            if (inner >= (uint32_t)BIOME21WD_NODES) break;
            if (sp >= BIOME21WD_NODES) { problems++; break; }
            stack_idx[sp] = (int)inner;
            stack_depth[sp] = d;
            sp++;
            nchild++;
            inner += step;
            if (inner >= (uint32_t)BIOME21WD_NODES) break;
        }
        if (nchild == 0) problems++;
    }
    if (visited != BIOME21WD_NODES) problems++;
    if (leaves != 7593) problems++;

    free(seen);
    free(stack_idx);
    free(stack_depth);
    return problems;
}
