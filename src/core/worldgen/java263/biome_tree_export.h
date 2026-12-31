#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Read-only export of the overworld biome RTree tables for the OpenCL
 * backend.  Tree ids match GATE263_TREE_*: 0=263, 1=262, 2=264, 3=215,
 * 4=21wd, 5=20, 6=18, 7=192, 8=194, 9=120.  `distancePlus` is 1 only for
 * 26.4 (MC-262252 fix). */
typedef struct {
    const uint64_t* nodes;
    int nodeCount;
    const int32_t (*params)[2];
    int paramCount;
    const uint32_t* steps;
    int stepCount;
    int order;
    int distancePlus;
} BiomeTreeExport;

int biome263_export_tree(int tree, BiomeTreeExport* out);
#ifdef __cplusplus
}
#endif
