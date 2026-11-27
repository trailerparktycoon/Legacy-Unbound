/* code\iop\intq.c: its alarm parameters (ap, a file static in the
 * original), shared with the .bss unit that defines it. */
#ifndef IOP_INTQ_H
#define IOP_INTQ_H

struct alarm_param_s {
    int kon[2];
    int koff[2];
};

#endif
