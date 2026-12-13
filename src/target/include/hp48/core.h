
/* $Id: core.h,v 1.1.1.2 1995/07/11 22:16:41 alex Exp $
 * Core memory support functions (back layer for malloc)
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

#ifndef _CORE_H
#define _CORE_H
#include <sys/types.h>

	struct hp_object;

	size_t sys_coreleft(void);

	void  *sys_malloc(size_t);

	void   sys_exit(struct hp_object *) 	__attribute__ ((noreturn));

#endif

