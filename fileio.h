#ifndef FILEIO_H
#define FILEIO_H

/*
 * fileio.h - SAVE and LOAD in the save-file format of Appendix A.
 */

#include "store.h"
#include "cart.h"

void cmd_save(const Store *s, const char *file);
void cmd_load(Store *s, CartList *carts, const char *file);

#endif
