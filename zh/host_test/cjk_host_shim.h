#ifndef CJK_HOST_SHIM_H
#define CJK_HOST_SHIM_H

//-------------------------------------------------------------------
// Host side stand-ins for the CHDK wrappers used by lib/font/cjk_font.c.
// Only used by zh/host_test (compiled with -DCJK_FONT_HOST_TEST); the
// camera build uses CHDK's own headers instead.
//-------------------------------------------------------------------

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

#define umalloc(n) malloc(n)
#define ufree(p)   free(p)

#endif
