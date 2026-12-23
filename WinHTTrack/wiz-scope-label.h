/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors */

#ifndef WIZ_SCOPE_LABEL_H
#define WIZ_SCOPE_LABEL_H

#include <stddef.h>

/* Write fmt into dst with its first "%s" replaced by host, each '&' of host doubled so it
   is not read as a mnemonic. Any other '%' is copied as is. False, and dst emptied, when
   an argument is NULL or the result does not fit in dstsize bytes. Callable anywhere. */
bool WizScopeLabel(const char *fmt, const char *host, char *dst, size_t dstsize);

#endif
