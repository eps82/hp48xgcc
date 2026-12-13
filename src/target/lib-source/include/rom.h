/*
 * Calculator target ROM entry dispatcher.
 * Selects HP49G/HP50g entries when compiled with -mhp49 (-D__HP49__),
 * otherwise defaults to HP48SX/GX.
 */
#ifndef _HP48XGCC_ROM_H
#define _HP48XGCC_ROM_H

#ifdef __HP49__
#include "rom_hp49.h"
#else
#include "rom_hp48.h"
#endif

#endif /* _HP48XGCC_ROM_H */
