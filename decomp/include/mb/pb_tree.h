/* Types code\mb\pb_tree.c uses, from shell3D.pdb. */
#ifndef MB_PB_TREE_H
#define MB_PB_TREE_H

#include "mb/pb_global.h"
#include "mb/pb_window.h"
#include "mb/mb_window.h"
#include "shared/mb_node.h"

/* enum MBNODE_TYPE, struct mbnode's type */
enum MBNODE_TYPE {
    EMPTY_NODE = 0,
    NULL_NODE = 1,
    OBJECT_NODE = 2,
    ALPHATREE_NODE = 3,
    NOALPHASORT_NODE = 4,
    DRAW_SPECIAL_NODE = 5,
    MESH_OBJECT_NODE = 6,
    SORT_OBJECTS_NODE = 7,
    DIST_OBJECTS_NODE = 8,
    PSYS_DRAW_NODE = 9,
    POLY_NODE = 10,
    POLY_SHADOW_NODE = 11,
    OBJECT_BLIT_NODE = 12,
    BLIT_NODE = 13,
    PSYS_NODE = 14,
    FONT_NODE = 15
};

#endif
