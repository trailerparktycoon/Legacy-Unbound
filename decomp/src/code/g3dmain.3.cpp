// code\g3dmain.cpp, the pad manager's constructor and destructor (.text
// 0x11870-0x118B0), built with /GX (config/xbox/cflags.txt): its gcontrolpad
// array is built and torn down with the EH vector iterators ??_L and ??_M.
// gcontrolpad's empty destructor is a bare `ret` the retail link folded into
// AudioEndGame; symbols_manual.txt gives that address both names.
#include "shell3d/gcontrolpads.h"

gcontrolpadmanager::gcontrolpadmanager()
{
}

gcontrolpadmanager::~gcontrolpadmanager()
{
}
