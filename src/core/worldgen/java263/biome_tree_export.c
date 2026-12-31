#include "biome_tree_export.h"
#include "biome_tree_262_exact.h"
#include "biome_tree_263_exact.h"
#include "biome_tree_264_exact.h"
#include "../cubiomes_port/tables/btree215.h"
#include "../cubiomes_port/tables/btree21wd.h"
#include "../cubiomes_port/tables/btree20.h"
#include "../cubiomes_port/tables/btree18.h"
#include "../cubiomes_port/tables/btree192.h"
#include "../cubiomes_port/tables/btree19.h"

#define EXPORT_CASE(tag, arr, plus)                                            \
    case tag:                                                                  \
        out->nodes = arr##_nodes;                                              \
        out->nodeCount = (int)(sizeof(arr##_nodes) / sizeof(arr##_nodes[0]));   \
        out->params = arr##_param;                                             \
        out->paramCount = (int)(sizeof(arr##_param) / sizeof(arr##_param[0]));  \
        out->steps = arr##_steps;                                              \
        out->stepCount = (int)(sizeof(arr##_steps) / sizeof(arr##_steps[0]));   \
        out->order = (int)(arr##_order);                                       \
        out->distancePlus = plus;                                              \
        return 1

int biome263_export_tree(int tree, BiomeTreeExport* out) {
    if (!out) return 0;
    switch (tree) {
        EXPORT_CASE(0, btree263x, 0);
        EXPORT_CASE(1, btree262x, 0);
        EXPORT_CASE(2, btree264x, 1);
        EXPORT_CASE(3, btree215, 0);
        EXPORT_CASE(4, btree21wd, 0);
        EXPORT_CASE(5, btree20, 0);
        EXPORT_CASE(6, btree18, 0);
        EXPORT_CASE(7, btree192, 0);
        EXPORT_CASE(8, btree19, 0);
        EXPORT_CASE(9, btree20, 0);
        default: return 0;
    }
}
