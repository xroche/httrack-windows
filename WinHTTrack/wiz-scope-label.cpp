/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   The host-scope labels of the "Link detected" dialog. Kept free of MFC so
   tools/test-wiz-scope-label.py can run it on Linux. */

#include "wiz-scope-label.h"

#include <string.h>

/* Append one byte; false when dst has no room left for it and the NUL. */
static bool put(char *dst, size_t dstsize, size_t *len, char c)
{
  if (*len >= dstsize - 1)
    return false;
  dst[(*len)++] = c;
  return true;
}

bool WizScopeLabel(const char *fmt, const char *host, char *dst, size_t dstsize)
{
  size_t len = 0;
  bool filled = false;

  if (dst == NULL || dstsize == 0)
    return false;
  dst[0] = '\0';
  if (fmt == NULL || host == NULL)
    return false;
  while (*fmt != '\0') {
    if (!filled && fmt[0] == '%' && fmt[1] == 's') {
      const char *h;

      for(h = host ; *h != '\0' ; h++) {
        if (*h == '&' && !put(dst, dstsize, &len, '&'))
          goto overflow;
        if (!put(dst, dstsize, &len, *h))
          goto overflow;
      }
      filled = true;
      fmt += 2;
    } else if (!put(dst, dstsize, &len, *fmt++))
      goto overflow;
  }
  dst[len] = '\0';
  return true;

overflow:
  dst[0] = '\0';
  return false;
}
