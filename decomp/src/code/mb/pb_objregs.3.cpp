// code\mb\pb_objregs.cpp, continued: pbSetDORegs, from the whole-object
// source (see pb_objregs.cpp). Non-matching: taking &pb_obj_info->nregs
// before oi gives the original's spilled pointer, but the original then
// copies oi into ebx and reuses edi for zatr_xor and nregs; ours keeps oi
// in edi. Register choice only, put down to the compiler version.
#include "pb_objregs_whole.cpp"
