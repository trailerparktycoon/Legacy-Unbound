/* code\mb\mb_tree.c, MBTreeInit: the source is mb_tree_all.h. Not matching
 * (nonmatching.txt): the original pads the end of the second and third
 * inlined MBNewNode to a 16-byte label after a `jmp`, ours falls through. */
#define MB_TREE_UNIT 6
#include "mb_tree_all.h"
