/* $Id: main.h,v 1.1.1.3 1995/07/11 22:16:42 alex Exp $
 * Main module header file for HP48 C programs.
 * Copyright (C) 1994 Alex T Ramos
 *
 * This file is part of the HP48 C Library, which is part of hp48xgcc.
 *
 * hp48xgcc is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 *
 * hp48xgcc is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with hp48xgcc; see the file COPYING.  If not, write to
 * the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#ifndef _MAIN_H
#define _MAIN_H
#include <hp48/object.h>

int	main (int, char **);

extern	unsigned _hp_user_stack(void);
#define _STACK(level) (*(hp_object **)(level*5+_hp_user_stack()))

#endif

