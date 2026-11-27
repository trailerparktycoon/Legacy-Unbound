// code\g3dmain.cpp, dynamic initialisers (.text$x 0xC0750-0xC07B0): $E8
// sets a global to a .rdata float times 0.1f, $E10 and $E12 construct the
// file's two 24-entry pad arrays (12- and 8-byte elements; both element
// constructors are the folded empty gcontrolpad one). The globals stay in
// their .bss unit and the .CRT$XCU table stays in the asm data, so these are
// written as plain functions in the .text$x group instead of real
// initialised objects; symbols_manual.txt names them `_$E8` and so on.
#include "shell3d/gcontrolpads.h"

#pragma code_seg(".text$x")

extern "C" {
extern float lbl_001142DC;
extern float lbl_00132D10;
extern char lbl_00132B30[0x120];
extern char lbl_00132C50[0xC0];

void $E8(void)
{
    lbl_00132D10 = lbl_001142DC * 0.1f;
}

void $E10(void)
{
    char *p = lbl_00132B30;
    int n = 24;

    do {
        ((gcontrolpad *)p)->gcontrolpad::gcontrolpad();
        p += 12;
    } while (--n);
}

void $E12(void)
{
    char *p = lbl_00132C50;
    int n = 24;

    do {
        ((gcontrolpad *)p)->gcontrolpad::gcontrolpad();
        p += 8;
    } while (--n);
}
}
