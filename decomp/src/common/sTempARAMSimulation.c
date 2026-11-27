/* A communal variable, used by code/iop/dcs.c, which the XDK linker
 * allocated in .bss after every object's own .bss. A plain `T x[N];` would
 * stay communal and land after everything; the explicit zero initialiser
 * makes cl put it in this object's .bss, where the unit's range places it
 * (docs/build.md, "Data units"). Sizes are from shell3D.pdb's section
 * contributions; the element types are not recorded there. */

/* IOP audio RAM simulation: IOPWorkerThread's sample memory. */
unsigned char sTempARAMSimulation[0x9E0000] = {0};
