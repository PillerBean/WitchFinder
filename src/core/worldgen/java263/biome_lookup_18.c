/* Exact legacy Minecraft 1.18–1.18.2 overworld RTree lookup (cubiomes 64-bit node encoding).
 *
 * Layout of the tree data (../cubiomes_port/tables/btree18.h):
 *   - node: low 6 bytes = parameter index (temperature,humidity,continentalness,
 *     erosion,depth,weirdness); high 2 bytes = 0xFF00|biome (leaf) or the index
 *     of the first child (internal).
 *   - children of node `idx` at walk depth `d`: inner, inner+step, inner+2*step ...
 *     where step = btree18_steps[d]; the do/while level-skip is identical to
 *     cubiomes' get_resulting_node and is needed only for the 13-leaf tail subtree.
 *   - order=10, steps={1111,111,11,1,0}, 8421 nodes, 7578 leaves, 114 params.
 *
 * Distance is Climate.Parameter.distance for 1.18–1.18.2:
 *   above = target - max; below = min - target; d = above>0 ? above : max(below,0)
 * No +1: MC-262252 applies to 26.4 only.
 */
#include "biome_lookup_18.h"
#include "../cubiomes_port/tables/btree18.h"
#include "biome263_names.h"

#include <stdlib.h>

#define BIOME18_ORDER  ((int)btree18_order)
#define BIOME18_NODES  ((int)(sizeof(btree18_nodes) / sizeof(btree18_nodes[0])))
#define BIOME18_PARAMS ((int)(sizeof(btree18_param) / sizeof(btree18_param[0])))
#define BIOME18_LEVELS ((int)(sizeof(btree18_steps) / sizeof(btree18_steps[0])))

static uint64_t biome18_np_dist(const uint64_t np[6], int idx)
{
    uint64_t ds = 0;
    uint64_t node = btree18_nodes[idx];
    int i;

    for (i = 0; i < 6; i++) {
        int k = (int)((node >> (8 * i)) & 0xFFu);
        int64_t t = (int64_t)np[i];
        int64_t mn = (int64_t)btree18_param[k][0];
        int64_t mx = (int64_t)btree18_param[k][1];
        int64_t a = t - mx;
        int64_t b = mn - t;
        int64_t d = a > 0 ? a : (b > 0 ? b : 0);
        ds += (uint64_t)(d * d);
    }
    return ds;
}

/* Exact translation of Climate.RTree.SubTree.search / the cubiomes
 * get_resulting_node walk (legacy: no MC-262252 +1). */
static int biome18_resulting_node(const uint64_t np[6], int idx, int alt,
                                  uint64_t ds, int depth)
{
    int d = depth;
    uint32_t step;
    uint64_t node;
    uint32_t inner;
    int leaf;
    int i;

    if (d < 0 || d >= BIOME18_LEVELS) return idx;
    if (btree18_steps[d] == 0) return idx;

    /* do { step = steps[d]; d++; } while (idx + step >= len); */
    for (;;) {
        if (d >= BIOME18_LEVELS) return idx;
        step = btree18_steps[d];
        d++;
        if (idx + (int)step < BIOME18_NODES) break;
    }
    if (step == 0) return idx; /* not reached for this tree */

    node = btree18_nodes[idx];
    inner = (uint32_t)(node >> 48);
    leaf = alt;

    for (i = 0; i < BIOME18_ORDER; i++) {
        if (inner >= (uint32_t)BIOME18_NODES) break; /* not reached in this tree */
        {
            uint64_t ds_inner = biome18_np_dist(np, (int)inner);
            if (ds_inner < ds) {
                int leaf2 = biome18_resulting_node(np, (int)inner, leaf, ds, d);
                uint64_t ds_leaf2 = (inner == (uint32_t)leaf2)
                                        ? ds_inner
                                        : biome18_np_dist(np, leaf2);
                if (ds_leaf2 < ds) {
                    ds = ds_leaf2;
                    leaf = leaf2;
                }
            }
        }
        inner += step;
        if (inner >= (uint32_t)BIOME18_NODES) break;
    }
    return leaf;
}

int biome18_lookup_u64(const uint64_t np[6])
{
    int idx = biome18_resulting_node(np, 0, 0, ~(uint64_t)0, 0);
    return (int)((btree18_nodes[idx] >> 48) & 0xFFu);
}

int biome18_lookup(const int64_t np[6])
{
    uint64_t u[6];
    int i;
    for (i = 0; i < 6; i++) u[i] = (uint64_t)np[i];
    return biome18_lookup_u64(u);
}

const char *biome18_biome_name(int biome_id)
{
    size_t i;
    for (i = 0; i < sizeof(biome263_names) / sizeof(biome263_names[0]); i++) {
        if (biome263_names[i].id == biome_id) return biome263_names[i].name;
    }
    return "unknown";
}

int biome18_is_swamp(int biome_id)
{
    return biome_id == BIOME18_BIOME_SWAMP;
}

int biome18_tree_order(void)    { return BIOME18_ORDER; }
int biome18_tree_node_count(void) { return BIOME18_NODES; }
int biome18_tree_param_count(void) { return BIOME18_PARAMS; }

int biome18_tree_leaf_count(void)
{
    int i, n = 0;
    for (i = 0; i < BIOME18_NODES; i++) {
        if ((btree18_nodes[i] >> 56) == 0xFFu) n++;
    }
    return n;
}

int biome18_tree_steps(int depth)
{
    if (depth < 0 || depth >= BIOME18_LEVELS) return -1;
    return (int)btree18_steps[depth];
}

int biome18_validate_tree(void)
{
    int problems = 0;
    int i;
    unsigned char *seen;
    int *stack_idx;
    int *stack_depth;
    int sp = 0, visited = 0, leaves = 0;

    if (BIOME18_ORDER != 10 || BIOME18_NODES != 8421 ||
        BIOME18_PARAMS != 114 || BIOME18_LEVELS != 5) problems++;
    if (btree18_steps[0] != 1111 || btree18_steps[1] != 111 || btree18_steps[2] != 11 || btree18_steps[3] != 1 || btree18_steps[4] != 0) problems++;
    if (biome18_tree_leaf_count() != 7578) problems++;

    for (i = 0; i < BIOME18_NODES; i++) {
        uint64_t node = btree18_nodes[i];
        int k;
        for (k = 0; k < 6; k++) {
            if ((int)((node >> (8 * k)) & 0xFFu) >= BIOME18_PARAMS) problems++;
        }
        if ((node >> 56) != 0xFFu) {
            if ((uint32_t)(node >> 48) >= (uint32_t)BIOME18_NODES) problems++;
        }
    }

    seen = (unsigned char *)calloc((size_t)BIOME18_NODES, sizeof(unsigned char));
    stack_idx = (int *)malloc(sizeof(int) * (size_t)BIOME18_NODES);
    stack_depth = (int *)malloc(sizeof(int) * (size_t)BIOME18_NODES);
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
        if (idx < 0 || idx >= BIOME18_NODES || seen[idx]) { problems++; continue; }
        seen[idx] = 1;
        visited++;
        node = btree18_nodes[idx];

        if (depth >= BIOME18_LEVELS) { problems++; continue; }
        if (btree18_steps[depth] == 0) {
            if ((node >> 56) == 0xFFu) leaves++;
            else problems++;
            continue;
        }
        if ((node >> 56) == 0xFFu) { problems++; continue; }

        d = depth;
        for (;;) {
            if (d >= BIOME18_LEVELS) { problems++; step = 0; break; }
            step = btree18_steps[d];
            d++;
            if (idx + (int)step < BIOME18_NODES) break;
        }
        if (step == 0) { problems++; continue; }

        inner = (uint32_t)(node >> 48);
        for (i = 0; i < BIOME18_ORDER; i++) {
            if (inner >= (uint32_t)BIOME18_NODES) break;
            if (sp >= BIOME18_NODES) { problems++; break; }
            stack_idx[sp] = (int)inner;
            stack_depth[sp] = d;
            sp++;
            nchild++;
            inner += step;
            if (inner >= (uint32_t)BIOME18_NODES) break;
        }
        if (nchild == 0) problems++;
    }
    if (visited != BIOME18_NODES) problems++;
    if (leaves != 7578) problems++;

    free(seen);
    free(stack_idx);
    free(stack_depth);
    return problems;
}
