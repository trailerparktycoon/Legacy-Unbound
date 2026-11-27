// code\mb\pb_objregs.cpp, setLmapInfo to SetVertexFormat. The register-
// argument statics only build as the original did with their callers in the
// same translation unit, so this unit compiles the whole object
// (pb_objregs_whole.cpp); cc.py drops the functions outside its range and
// statics.txt exports the statics the asm pbSetDORegs calls.
#include "pb_objregs_whole.cpp"
