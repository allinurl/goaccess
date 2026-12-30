/**
 * util.c -- a set of handy functions to help parsing
 *    ______      ___
 *   / ____/___  /   | _____________  __________
 *  / / __/ __ \/ /| |/ ___/ ___/ _ \/ ___/ ___/
 * / /_/ / /_/ / ___ / /__/ /__/  __(__  |__  )
 * \____/\____/_/  |_\___/\___/\___/____/____/
 *
 * The MIT License (MIT)
 * Copyright (c) 2009-2026 Gerardo Orellana <hello @ goaccess.io>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#define _LARGEFILE_SOURCE
#define _LARGEFILE64_SOURCE
#define _FILE_OFFSET_BITS 64

#define _GNU_SOURCE
#define _DEFAULT_SOURCE

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <inttypes.h>
#include <regex.h>
#include <pthread.h>
#include <unistd.h>
#include <libgen.h>
#include <limits.h>
#include <wchar.h>

#include <netinet/in.h>
#include <sys/socket.h>

#include "util.h"

#include "error.h"
#include "labels.h"
#include "xmalloc.h"

/* Maximum number of decimal digits in a uint64_t value. */
#define UINT64_DECIMAL_DIGITS 20
/* Scaling decimal seconds to microseconds shifts the point six places. */
#define USEC_DECIMAL_PLACES 6
/* Durations in access logs use base ten, including the exponent. */
#define DECIMAL_RADIX 10
/* Round up when the first discarded digit represents at least half a unit. */
#define DECIMAL_ROUND_UP (DECIMAL_RADIX / 2)
/* Group decimal counts in threes for terminal overview readability. */
#define DECIMAL_DIGIT_GROUP 3
/* A separator appears only between complete groups of decimal digits. */
#define UINT64_GROUPED_DIGITS (UINT64_DECIMAL_DIGITS + (UINT64_DECIMAL_DIGITS - 1) / DECIMAL_DIGIT_GROUP)

pthread_mutex_t tz_mutex = PTHREAD_MUTEX_INITIALIZER;

/* HTTP status codes categories */
static const char *const code_type[] = {
  STATUS_CODE_0XX,
  STATUS_CODE_1XX,
  STATUS_CODE_2XX,
  STATUS_CODE_3XX,
  STATUS_CODE_4XX,
  STATUS_CODE_5XX,
};

/* HTTP status codes */
static const char *const codes[600] = {
  [0] = STATUS_CODE_0,
  [100] = STATUS_CODE_100, STATUS_CODE_101,
  [200] = STATUS_CODE_200, STATUS_CODE_201, STATUS_CODE_202, STATUS_CODE_203, STATUS_CODE_204,
  [205] = STATUS_CODE_205, STATUS_CODE_206, STATUS_CODE_207, STATUS_CODE_208,
  [218] = STATUS_CODE_218,
  [300] = STATUS_CODE_300, STATUS_CODE_301, STATUS_CODE_302, STATUS_CODE_303, STATUS_CODE_304,
  [305] = STATUS_CODE_305, NULL, STATUS_CODE_307, STATUS_CODE_308,
  [400] = STATUS_CODE_400, STATUS_CODE_401, STATUS_CODE_402, STATUS_CODE_403, STATUS_CODE_404,
  [405] = STATUS_CODE_405, STATUS_CODE_406, STATUS_CODE_407, STATUS_CODE_408, STATUS_CODE_409,
  [410] = STATUS_CODE_410, STATUS_CODE_411, STATUS_CODE_412, STATUS_CODE_413, STATUS_CODE_414,
  [415] = STATUS_CODE_415, STATUS_CODE_416, STATUS_CODE_417, STATUS_CODE_418, STATUS_CODE_419,
  [420] = STATUS_CODE_420, STATUS_CODE_421, STATUS_CODE_422, STATUS_CODE_423, STATUS_CODE_424,
  [425] = NULL, STATUS_CODE_426, NULL, STATUS_CODE_428, STATUS_CODE_429, STATUS_CODE_430,
  [431] = STATUS_CODE_431,
  [440] = STATUS_CODE_440,
  [444] = STATUS_CODE_444,
  [449] = STATUS_CODE_449,
  [450] = STATUS_CODE_450,
  [451] = STATUS_CODE_451,
  [460] = STATUS_CODE_460,
  [463] = STATUS_CODE_463, STATUS_CODE_464,
  [494] = STATUS_CODE_494,
  [495] = STATUS_CODE_495, STATUS_CODE_496, STATUS_CODE_497, STATUS_CODE_498, STATUS_CODE_499,
  [500] = STATUS_CODE_500, STATUS_CODE_501, STATUS_CODE_502, STATUS_CODE_503, STATUS_CODE_504,
  [505] = STATUS_CODE_505,
  [509] = STATUS_CODE_509,
  [520] = STATUS_CODE_520, STATUS_CODE_521, STATUS_CODE_522, STATUS_CODE_523, STATUS_CODE_524,
  STATUS_CODE_525, STATUS_CODE_526, STATUS_CODE_527,
  [529] = STATUS_CODE_529,
  [530] = STATUS_CODE_530,
  [540] = STATUS_CODE_540,
  [561] = STATUS_CODE_561,
  [598] = STATUS_CODE_598, STATUS_CODE_599,
};

/* Decode one display character, treating invalid bytes as single cells.
 *
 * On success, the consumed byte count is returned and width is set.
 * On invalid input, one byte is consumed and the conversion state is reset. */
static size_t
display_character (const char *str, size_t left, mbstate_t *state, int *width) {
  wchar_t ch = 0;
  size_t bytes = mbrtowc (&ch, str, left, state);

  *width = 1;
  if (bytes == (size_t) -1 || bytes == (size_t) -2 || !bytes) {
    memset (state, 0, sizeof (*state));
    return 1;
  }

  *width = MAX (wcwidth (ch), 0);
  return bytes;
}

/* Measure the display cells occupied by a string in the current locale.
 *
 * On success, the display width is returned.
 * For a null or empty string, zero is returned. */
size_t
str_cell_width (const char *str) {
  mbstate_t state = { 0 };
  size_t bytes = 0, left = str ? strlen (str) : 0, width = 0;
  int cells = 0;

  while (left) {
    bytes = display_character (str, left, &state, &cells);
    width += cells;
    str += bytes;
    left -= bytes;
  }

  return width;
}

/* Find the longest complete-character prefix fitting a display-cell limit.
 *
 * On success, the prefix length in bytes is returned.
 * If no character fits or the string is null, zero is returned. */
size_t
str_cell_prefix (const char *str, size_t limit) {
  mbstate_t state = { 0 };
  size_t bytes = 0, left = str ? strlen (str) : 0, length = 0, width = 0;
  int cells = 0;

  while (left) {
    bytes = display_character (str + length, left, &state, &cells);
    if (width + cells > limit)
      break;

    width += cells;
    length += bytes;
    left -= bytes;
  }

  return length;
}

const char *
basename_only (const char *path) {
  const char *base = strrchr (path, '/');
  return base ? base + 1 : path;
}

/* Return part of a string
 *
 * On error NULL is returned.
 * On success the extracted part of string is returned */
char *
substring (const char *str, int begin, int len) {
  char *buffer;
  if (str == NULL)
    return NULL;
  if (begin < 0)
    begin = strlen (str) + begin;
  if (begin < 0)
    begin = 0;
  if (len < 0)
    len = 0;
  if (((size_t) begin) > strlen (str))
    begin = strlen (str);
  if (((size_t) len) > strlen (&str[begin]))
    len = strlen (&str[begin]);
  if ((buffer = xmalloc (len + 1)) == NULL)
    return NULL;
  memcpy (buffer, &(str[begin]), len);
  buffer[len] = '\0';

  return buffer;
}

/* A pointer to the allocated memory of the new string
 *
 * On success, a pointer to a new string is returned */
char *
alloc_string (const char *str) {
  char *new = xmalloc (strlen (str) + 1);
  strcpy (new, str);
  return new;
}

/* A wrapper function to copy the first num characters of source to
 * destination. */
void
xstrncpy (char *dest, const char *source, const size_t dest_size) {
  strncpy (dest, source, dest_size);
  if (dest_size > 0) {
    dest[dest_size - 1] = '\0';
  } else {
    dest[0] = '\0';
  }
}

/* Drop an incomplete UTF-8 sequence from the end of a NUL-terminated
 * string.
 *
 * snprintf() truncates by bytes, so a multi-byte character that does not fit
 * in a fixed-size buffer is cut in the middle, leaving a lead byte and
 * possibly some continuation bytes at the end. The result is not valid UTF-8
 * and is written as such to the JSON and HTML outputs. */
void
utf8_trim_partial (char *s) {
  size_t len, i, need;
  unsigned char c;

  if (s == NULL || (len = strlen (s)) == 0)
    return;

  /* Walk back over continuation bytes (10xxxxxx) to the lead byte. */
  i = len - 1;
  while (i > 0 && len - i < 4 && ((unsigned char) s[i] & 0xC0) == 0x80)
    i--;

  c = (unsigned char) s[i];
  if (c < 0x80)
    return;

  if (c >= 0xF0)
    need = 4;
  else if (c >= 0xE0)
    need = 3;
  else if (c >= 0xC0)
    need = 2;
  else
    need = 1;

  if (len - i < need)
    s[i] = '\0';
}

/* Determine the length of the UTF-8 sequence at the start of s.
 *
 * Well-formed means as RFC 3629 defines it: no overlong forms, no
 * surrogates, nothing above U+10FFFF. An ill-formed sequence is measured as
 * its maximal subpart, the unit the Unicode Standard (section 3.9) replaces
 * with a single U+FFFD. s must be NUL-terminated; no byte past the NUL is
 * read.
 *
 * On a well-formed sequence, *valid is set to 1 and its length, 1 to 4, is
 * returned. Otherwise, *valid is set to 0 and the length of the maximal
 * subpart, 1 to 3, is returned. */
int
utf8_seq_len (const char *s, int *valid) {
  const unsigned char *u = (const unsigned char *) s;
  unsigned char lo = 0x80, hi = 0xBF;
  int n, i;

  *valid = 0;
  if (u[0] < 0x80) {
    *valid = 1;
    return 1;
  }
  if (u[0] >= 0xC2 && u[0] <= 0xDF)
    n = 2;
  else if (u[0] >= 0xE0 && u[0] <= 0xEF) {
    n = 3;
    if (u[0] == 0xE0)
      lo = 0xA0;                /* overlong */
    else if (u[0] == 0xED)
      hi = 0x9F;                /* surrogates */
  } else if (u[0] >= 0xF0 && u[0] <= 0xF4) {
    n = 4;
    if (u[0] == 0xF0)
      lo = 0x90;                /* overlong */
    else if (u[0] == 0xF4)
      hi = 0x8F;                /* above U+10FFFF */
  } else
    return 1;

  /* Only the second byte has the narrower range set above. */
  for (i = 1; i < n; i++) {
    if (u[i] < lo || u[i] > hi)
      return i;
    lo = 0x80;
    hi = 0xBF;
  }
  *valid = 1;
  return n;
}

/* A random string generator. */
void
genstr (char *dest, size_t len) {
  char set[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";

  for (; len > 0; --len)
    *dest++ = set[rand () % (sizeof (set) - 1)];
  *dest = '\0';
}

/* Count the number of matches on the string `s1` given a character `c`
 *
 * If the character is not found, 0 is returned
 * On success, the number of characters found */
int
count_matches (const char *s1, char c) {
  const char *ptr = s1;
  int n = 0;
  do {
    if (*ptr == c)
      n++;
  } while (*(ptr++));
  return n;
}

/* Simple but efficient uint32_t hashing. */
#if defined(__clang__) && defined(__clang_major__) && (__clang_major__ >= 4)
__attribute__((no_sanitize ("unsigned-integer-overflow")))
#if (__clang_major__ >= 12)
  __attribute__((no_sanitize ("unsigned-shift-base")))
#endif
#endif
  uint32_t
djb2 (const unsigned char *str) {
  uint32_t hash = 5381;
  int c;

  while ((c = *str++))
    hash = ((hash << 5) + hash) + c; /* hash * 33 + c */

  return hash;
}

/* Check whether the entire string matches the wildcard pattern.
 *
 * On success, 1 is returned.
 * On failure, 0 is returned. */
static int
wc_match (const char *wc, char *str) {
  const char *star = NULL;
  char *mark = NULL;

  while (*str) {
    if (*wc == '*') {
      star = ++wc;
      mark = str;
    } else if (*wc == '?' || (*wc && *wc == *str)) {
      wc++;
      str++;
    } else if (star) {
      wc = star;
      str = ++mark;
    } else {
      return 0;
    }
  }
  while (*wc == '*')
    wc++;

  return !*wc;
}

/**
 * Extracts the hostname part from a given URL.
 *
 * On error, NULL is returned.
 * On success, a dynamically allocated string containing the hostname is returned.
 */
static char *
extract_hostname (const char *url) {
  const char *start, *end;
  char *hostname = NULL;

  start = strstr (url, "://");
  if (start != NULL) {
    start += 3;
  } else {
    start = url;
  }

  end = strchr (start, '/');
  if (end == NULL) {
    /* no path, use the entire string */
    end = start + strlen (start);
  }

  hostname = xmalloc (end - start + 1);
  strncpy (hostname, start, end - start);
  hostname[end - start] = '\0';

  return hostname;
}

/* Generic routine to extract all groups from a string given a POSIX regex.
 *
 * If no match found or error, NULL is returned.
 * If match found, a string is returned. */
char *
regex_extract_string (const char *str, const char *regex, int max_groups, char const **err) {
  char *copy = NULL, *dest = NULL;
  int i, ret = 0;
  regex_t re;
  regmatch_t groups[max_groups];

  if (str == NULL || *str == '\0') {
    *err = "Invalid string.";
    return NULL;
  }

  if (regcomp (&re, regex, REG_EXTENDED)) {
    *err = "Unable to compile regular expression upon extraction";
    return NULL;
  }

  ret = regexec (&re, str, max_groups, groups, 0);
  if (ret == REG_NOMATCH) {
    *err = "Unable to match regular expression extraction.";
    goto out;
  }

  if (ret != 0) {
    *err = "Error while matching regular expression extraction.";
    goto out;
  }

  dest = xstrdup ("");
  for (i = 0; i < max_groups; ++i) {
    if (groups[i].rm_so == -1)
      break;

    copy = xstrdup (str);
    copy[groups[i].rm_eo] = 0;

    append_str (&dest, copy + groups[i].rm_so);
    free (copy);
  }

out:
  regfree (&re);

  return ret == 0 ? dest : NULL;
}

static int
handle_referer (const char *host, const char **referers, int referer_idx) {
  char *needle = NULL, *hostname = NULL;
  int i, ignore = 0;

  if (referer_idx == 0)
    return 0;

  if (host == NULL || *host == '\0')
    return 0;

  needle = xstrdup (host);
  for (i = 0; i < referer_idx; ++i) {
    if (referers[i] == NULL || *referers[i] == '\0')
      continue;

    if (strchr (referers[i], '*') != NULL || strchr (referers[i], '?') != NULL) {
      if (wc_match (referers[i], needle)) {
        ignore = 1;
        goto out;
      }
    } else {
      hostname = extract_hostname (host);
      if (strcmp (referers[i], hostname) == 0) {
        ignore = 1;
        free (hostname);
        goto out;
      }
      free (hostname);
    }
  }

out:
  free (needle);
  return ignore;
}

/* Determine if the given host needs to be ignored given the list of
 * referrers to ignore.
 *
 * On error, or the referrer is not found, 0 is returned
 * On success, or if the host needs to be ignored, 1 is returned */
int
ignore_referer (const char *host) {
  return handle_referer (host, conf.ignore_referers, conf.ignore_referer_idx);
}

/* Determine if the given host needs to be hidden given the list of
 * referrers to hide.
 *
 * On error, or the referrer is not found, 0 is returned
 * On success, or if the host needs to be ignored, 1 is returned */
int
hide_referer (const char *host) {
  return handle_referer (host, conf.hide_referers, conf.hide_referer_idx);
}

/* Convert an IP to its binary form. The buffer needs to hold an IPv6 address.
 *
 * If not a valid IP, 0 is returned.
 * On success, the address family is returned. */
static int
parse_ip (const char *ip, uint8_t *addr) {
  if (1 == inet_pton (AF_INET, ip, addr))
    return AF_INET;
  if (1 == inet_pton (AF_INET6, ip, addr))
    return AF_INET6;
  return 0;
}

/* Add an IP, a range of IPs (start-end) or a non-IP host to the list of IPs to
 * ignore. It's parsed here so that it doesn't need to be parsed again for each
 * log line. An invalid range is left without a family and a host, thus it
 * never matches. */
void
add_ignore_ip (const char *str) {
  GIgnoreIP *ignore = &conf.ignore_ips[conf.ignore_ip_idx++];
  char *start = NULL, *dash = NULL;

  /* single IP or host */
  if (strchr (str, '-') == NULL) {
    if ((ignore->family = parse_ip (str, ignore->start)))
      memcpy (ignore->end, ignore->start, sizeof (ignore->end));
    else if (*str != '\0')
      ignore->host = str;
    return;
  }

  /* split range */
  start = xstrdup (str);
  dash = strchr (start, '-');
  *dash = '\0';

  ignore->family = parse_ip (start, ignore->start);
  if (ignore->family != parse_ip (dash + 1, ignore->end))
    ignore->family = 0;
  free (start);
}

/* Determine if the given IP needs to be ignored given the list of IPs
 * to ignore.
 *
 * On error, or not within the range, 0 is returned
 * On success, or if within the range, 1 is returned */
int
ip_in_range (const char *ip) {
  const GIgnoreIP *ignore = NULL;
  uint8_t addr[16];
  size_t len = 0;
  int i, family = 0;

  if (ip == NULL || *ip == '\0')
    return 0;

  family = parse_ip (ip, addr);
  len = family == AF_INET ? sizeof (struct in_addr) : sizeof (struct in6_addr);

  for (i = 0; i < conf.ignore_ip_idx; ++i) {
    ignore = &conf.ignore_ips[i];
    if (ignore->family != family)
      continue;

    /* not an IP, matches the exact text */
    if (family == 0) {
      if (ignore->host != NULL && strcmp (ip, ignore->host) == 0)
        return 1;
    }
    /* matches single IP or within range */
    else if (memcmp (addr, ignore->start, len) >= 0 && memcmp (addr, ignore->end, len) <= 0) {
      return 1;
    }
  }

  return 0;
}

/* Searches the array of output formats for the given extension value.
 *
 * If not found, 1 is returned.
 * On success, the given filename is malloc'd and assigned and 0 is
 * returned. */
int
find_output_type (char **filename, const char *ext, int alloc) {
  int i;
  const char *dot = NULL;

  for (i = 0; i < conf.output_format_idx; ++i) {
    /* for backwards compatibility. i.e., -o json  */
    if (strcmp (conf.output_formats[i], ext) == 0)
      return 0;

    if ((dot = strrchr (conf.output_formats[i], '.')) != NULL && strcmp (dot + 1, ext) == 0) {
      if (alloc)
        *filename = xstrdup (conf.output_formats[i]);
      return 0;
    }
  }

  return 1;
}

/* Validates the '-o' filename extension for any of:
 * 1) .csv
 * 2) .json
 * 3) .html
 *
 * Return Value
 * 1: valid
 * 0: invalid
 * -1: non-existent extension
 */
int
valid_output_type (const char *filename) {
  const char *ext = NULL;
  size_t sl;

  if ((ext = strrchr (filename, '.')) == NULL)
    return -1;

  ext++;
  /* Is extension 3<=len<=4? */
  sl = strlen (ext);
  if (sl < 3 || sl > 4)
    return 0;

  if (strcmp ("html", ext) == 0)
    return 1;

  if (strcmp ("json", ext) == 0)
    return 1;

  if (strcmp ("csv", ext) == 0)
    return 1;

  return 0;
}

/* Get the path to the user config file (ie. HOME/.goaccessrc).
 *
 * On error, it returns NULL.
 * On success, the path of the user config file is returned. */
char *
get_user_config (void) {
  char *user_home = NULL, *path = NULL;
  size_t len;

  user_home = getenv ("HOME");
  if (user_home == NULL)
    return NULL;

  len = snprintf (NULL, 0, "%s/.goaccessrc", user_home) + 1;
  path = xmalloc (len);
  snprintf (path, len, "%s/.goaccessrc", user_home);

  return path;
}

/* Get the path to the global config file.
 *
 * On success, the path of the global config file is returned. */
char *
get_global_config (void) {
  char *path = NULL;
  size_t len;

  len = snprintf (NULL, 0, "%s/goaccess/goaccess.conf", SYSCONFDIR) + 1;
  path = xmalloc (len);
  snprintf (path, len, "%s/goaccess/goaccess.conf", SYSCONFDIR);

  return path;
}

/* A self-checking wrapper to convert_date().
 *
 * On error, a newly malloc'd '---' string is returned.
 * On success, a malloc'd 'Ymd' date is returned. */
char *
get_visitors_date (const char *odate, const char *from, const char *to) {
  char date[DATE_TIME] = "";    /* Ymd */

  memset (date, 0, sizeof *date);
  /* verify we have a valid date conversion */
  if (convert_date (date, odate, from, to, DATE_TIME) == 0)
    return xstrdup (date);

  LOG_DEBUG (("invalid date: %s", odate));
  return xstrdup ("---");
}

static time_t
tm2time (const struct tm *src) {
  struct tm tmp;

  tmp = *src;
  return timegm (&tmp) - src->tm_gmtoff;
}

void
set_tz (void) {
  /* this will persist for the duration of the program but also assumes that all
   * threads have the same conf.tz_name values */
  static char tz[TZ_NAME_LEN] = { 0 };

  if (!conf.tz_name)
    return;

  if (pthread_mutex_lock (&tz_mutex) != 0) {
    LOG_DEBUG (("Failed to acquire tz_mutex"));
    return;
  }

  snprintf (tz, TZ_NAME_LEN, "TZ=%s", conf.tz_name);
  if ((putenv (tz)) != 0) {
    int old_errno = errno;
    LOG_DEBUG (("Can't set TZ env variable %s: %s: %d\n", tz, strerror (old_errno), old_errno));
    goto release;
  }

  tzset ();

release:

  if (pthread_mutex_unlock (&tz_mutex) != 0) {
    LOG_DEBUG (("Failed to release tz_mutex"));
  }

  return;
}

#if defined(__linux__) && !defined(__GLIBC__)
static int
parse_tz_specifier (const char *str, const char *fmt, struct tm *tm) {
  char *fmt_notz = NULL, *p = NULL, *end = NULL, *ptr = NULL;
  int tz_offset_hours = 0, tz_offset_minutes = 0, neg = 0;

  /* new format string that excludes %z */
  fmt_notz = xstrdup (fmt);

  p = strstr (fmt_notz, "%z");
  if (p != NULL)
    *p = '\0';

  /* parse date/time without timezone offset */
  end = strptime (str, fmt_notz, tm);
  free (fmt_notz);
  if (end == NULL)
    return 1;

  /* bail early if no timezone offset is expected */
  if (*end == '\0') {
    tm->tm_gmtoff = 0;
    return 0;
  }

  /* try to parse timezone offset else bail early, +/-0500 */
  if ((*end != '+' && *end != '-') || strlen (end) < 4)
    return 1;

  /* divide by 100 to extract the hours part (e.g., 400 / 100 = 4) */
  tz_offset_hours = labs (strtol (end, &ptr, 10)) / 100;
  if (*ptr != '\0')
    return 1;

  if (strlen (end) >= 5) {
    /* minutes part of the offset is present */
    tz_offset_minutes = strtol (end + 3, &ptr, 10);
    if (*ptr != '\0')
      return 1;
  }

  neg = (*end == '-');
  tm->tm_gmtoff = (tz_offset_hours * 3600 + tz_offset_minutes * 60) * (neg ? -1 : 1);

  return 0;
}
#endif

/* Format the given date/time according the given format.
 *
 * On error, 1 is returned.
 * On success, 0 is returned. */
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
int
str_to_time (const char *str, const char *fmt, struct tm *tm, int tz) {
  time_t t;
  char *end = NULL, *sEnd = NULL;
  unsigned long long ts = 0;
  int us, ms;
#if !defined(__GLIBC__)
  int se;
#endif

  time_t seconds = 0;

  if (str == NULL || *str == '\0' || fmt == NULL || *fmt == '\0')
    return 1;

  us = strcmp ("%f", fmt) == 0;
  ms = strcmp ("%*", fmt) == 0;
#if !defined(__GLIBC__)
  se = strcmp ("%s", fmt) == 0;
#endif

  /* check if char string needs to be converted from milli/micro seconds */
  /* note that MUSL doesn't have %s under strptime(3) */
#if !defined(__GLIBC__)
  if (se || us || ms) {
#else
  if (us || ms) {
#endif
    errno = 0;

    ts = strtoull (str, &sEnd, 10);
    if (str == sEnd || *sEnd != '\0' || errno == ERANGE)
      return 1;

    seconds = (us) ? ts / SECS : ((ms) ? ts / MILS : ts);

    if (conf.tz_name && tz)
      set_tz ();

    /* if GMT needed, gmtime_r instead of localtime_r. */
    localtime_r (&seconds, tm);

    return 0;
  }
#if defined(__linux__) && !defined(__GLIBC__)
  if (parse_tz_specifier (str, fmt, tm))
    return -1;
#else
  end = strptime (str, fmt, tm);
  if (end == NULL || *end != '\0')
    return 1;
#endif

  if (!tz || !conf.tz_name)
    return 0;

  if ((t = tm2time (tm)) == -1) {
    LOG_DEBUG (("Can't set time via tm2time() %s: %s\n", str, strerror (errno)));
    return 0;
  }

  set_tz ();
  localtime_r (&t, tm);

  return 0;
}

/* Convert a date from one format to another and store in the given buffer.
 *
 * On error, 1 is returned.
 * On success, 0 is returned. */
int
convert_date (char *res, const char *data, const char *from, const char *to, int size) {
  struct tm tm;

  memset (&tm, 0, sizeof (tm));
  timestamp = time (NULL);
  localtime_r (&timestamp, &now_tm);

  /* This assumes that the given date is already in the correct timezone. */
  if (str_to_time (data, from, &tm, 0) != 0)
    return 1;

  /* if not a timestamp, use current year if not passed */
  if (!has_timestamp (from) && strpbrk (from, "Yy") == NULL)
    tm.tm_year = now_tm.tm_year;

  if (strftime (res, size, to, &tm) <= 0)
    return 1;

  return 0;
}

#pragma GCC diagnostic warning "-Wformat-nonliteral"

/* Determine if the given IP is a valid IPv4/IPv6 address.
 *
 * On error, 1 is returned.
 * On success, 0 is returned. */
int
invalid_ipaddr (const char *str, int *ipvx) {
  union {
    struct sockaddr addr;
    struct sockaddr_in6 addr6;
    struct sockaddr_in addr4;
  } a;

  (*ipvx) = TYPE_IPINV;
  if (str == NULL || *str == '\0')
    return 1;

  memset (&a, 0, sizeof (a));
  if (1 == inet_pton (AF_INET, str, &a.addr4.sin_addr)) {
    (*ipvx) = TYPE_IPV4;
    return 0;
  } else if (1 == inet_pton (AF_INET6, str, &a.addr6.sin6_addr)) {
    (*ipvx) = TYPE_IPV6;
    return 0;
  }

  return 1;
}

/* Check whether a socket address is IPv4, IPv6, or IPv4-mapped loopback.
 *
 * On a loopback address, non-zero is returned.
 * On any other address or address family, 0 is returned. */
int
is_loopback_address (const struct sockaddr *addr) {
  const struct sockaddr_in6 *ipv6 = NULL;
  uint32_t ipv4 = 0;

  if (addr->sa_family == AF_INET) {
    ipv4 = ((const struct sockaddr_in *) addr)->sin_addr.s_addr;
  } else if (addr->sa_family == AF_INET6) {
    ipv6 = (const struct sockaddr_in6 *) addr;
    if (IN6_IS_ADDR_LOOPBACK (&ipv6->sin6_addr))
      return 1;
    if (!IN6_IS_ADDR_V4MAPPED (&ipv6->sin6_addr))
      return 0;

    memcpy (&ipv4, ipv6->sin6_addr.s6_addr + sizeof (ipv6->sin6_addr) - sizeof (ipv4), sizeof (ipv4));
  } else {
    return 0;
  }

  /* The entire 127.0.0.0/8 range is loopback, including mapped IPv4 addresses. */
  return (ntohl (ipv4) & IN_CLASSA_NET) == (INADDR_LOOPBACK & IN_CLASSA_NET);
}

/* Encode a data key and a unique visitor's key to a new uint64_t key. The
  * pair is ordered: x always occupies the high word, since (x,y) and (y,x)
  * are distinct pairs.
  *
  * ###NOTE: THIS LIMITS THE MAX VALUE OF A DATA TABLE TO uint32_t
  * WILL NEED TO CHANGE THIS IF WE GO OVER uint32_t
  */
uint64_t
u64encode (uint32_t x, uint32_t y) {
  return ((uint64_t) x << 32) | y;
}

/* FNV-1a 64-bit hashing constants */
#define FNV64_OFFSET 0xCBF29CE484222325ULL
#define FNV64_PRIME  0x100000001B3ULL

/* Build a 64-bit fingerprint identifying a unique visitor from the host and
 * the user agent hash. The date is not part of the fingerprint since visitor
 * tables are already partitioned by date. Only fields recoverable from the
 * legacy "DATE|IP|UA-hex" key strings may participate, so persisted
 * databases can be migrated exactly.
 *
 * On success, the non-zero visitor fingerprint is returned. */
uint64_t
visitor_fingerprint (const char *host, uint32_t agent_hash) {
  uint64_t h = FNV64_OFFSET;
  const char *p;

  for (p = host; *p; p++) {
    h = (h ^ (uint8_t) * p) * FNV64_PRIME;
  }
  h = (h ^ agent_hash) * FNV64_PRIME;

  /* zero is reserved to mean "no fingerprint" */
  return h ? h : UINT64_MAX;
}

/* Mask an IP address using the selected level and mapped address policy.
 *
 * On success, 1 is returned.
 * On an invalid address, level or output buffer size, 0 is returned. */
int
mask_ip_address (const char *host, char *masked, size_t size, unsigned int level, int mapped_as_ipv4) {
  /* Retained bytes for levels 1, 2 and 3: IPv4 /24,/16,/8; IPv6 /64,/48,/32. */
  static const unsigned int keep4[] = { 3, 2, 1 }, keep6[] = { 8, 6, 4 };
  struct in_addr addr4 = { 0 };
  struct in6_addr addr6 = { 0 };
  unsigned int keep = 0;

  if (level == 0 || level > ARRAY_SIZE (keep4))
    return 0;

  if (inet_pton (AF_INET, host, &addr4) == 1) {
    keep = keep4[level - 1];
    memset ((uint8_t *) &addr4 + keep, 0, sizeof (addr4) - keep);
    return inet_ntop (AF_INET, &addr4, masked, size) != NULL;
  }
  if (inet_pton (AF_INET6, host, &addr6) != 1)
    return 0;

  /* The embedded IPv4 address occupies the final four bytes after the mapped prefix. */
  if (mapped_as_ipv4 && IN6_IS_ADDR_V4MAPPED (&addr6))
    keep = sizeof (addr6.s6_addr) - sizeof (addr4) + keep4[level - 1];
  else
    keep = keep6[level - 1];

  memset (addr6.s6_addr + keep, 0, sizeof (addr6.s6_addr) - keep);
  return inet_ntop (AF_INET6, &addr6, masked, size) != NULL;
}

/* Decode a uint64_t number into the original two uint32_t  */
void
u64decode (uint64_t n, uint32_t *x, uint32_t *y) {
  *x = (uint64_t) n >> 32;
  *y = (uint64_t) n & 0xFFFFFFFF;
}

/* Use a fixed width so callers with a narrower off_t receive the full file size.
 *
 * On success, the file size in bytes is returned.
 * On failure, -1 is returned. */
int64_t
file_size (const char *filename) {
  struct stat st;

  if (stat (filename, &st) == 0)
    return st.st_size;

  LOG_DEBUG (("Can't determine size of %s: %s\n", filename, strerror (errno)));

  return -1;
}

/* Determine if the given status code is within the list of status
 * codes and find out the status type/category.
 *
 * If not found, "Unknown" is returned.
 * On success, the status code type/category is returned. */
const char *
verify_status_code_type (int code) {
  if (code < 0 || code > 599 || code_type[code / 100] == NULL)
    return "Unknown";

  return code_type[code / 100];
}

/* Determine if the given status code is within the list of status
 * codes.
 *
 * If not found, "Unknown" is returned.
 * On success, the status code is returned. */
const char *
verify_status_code (int code) {
  if (code < 0 || code > 599 || code_type[code / 100] == NULL || codes[code] == NULL)
    return "Unknown";

  return codes[code];
}

int
is_valid_http_status (int code) {
  return code >= 0 && code <= 599 && code_type[code / 100] != NULL && codes[code] != NULL;
}

/* Convert a string made only of decimal digits into an unsigned 64-bit
 * integer.
 *
 * strtoull() alone also takes leading blanks and a sign, and silently turns
 * a "-N" input into a huge positive value.
 *
 * On success, 0 is returned and the converted value is assigned.
 * On an empty, signed, non-numeric or out-of-range string, 1 is returned. */
int
str_to_uint64 (const char *str, uint64_t *value) {
  char *end = NULL;
  unsigned long long parsed = 0;

  if (!isdigit ((unsigned char) *str))
    return 1;

  errno = 0;
  parsed = strtoull (str, &end, 10);
  if (*end != '\0' || errno == ERANGE)
    return 1;

  *value = parsed;

  return 0;
}

/* Shift the decimal point by the exponent of a duration in scientific notation.
 *
 * On success, the position is updated and 0 is returned.
 * On a malformed exponent or overflow, 1 is returned. */
static int
apply_exponent (const char *suffix, int64_t *point) {
  char *end = NULL;
  int64_t exponent = 0;

  if (*suffix != 'e' && *suffix != 'E')
    return 1;
  ++suffix;
  if (isspace ((unsigned char) *suffix))
    return 1;

  errno = 0;
  exponent = strtoll (suffix, &end, DECIMAL_RADIX);
  if (suffix == end || *end != '\0' || errno == ERANGE)
    return 1;

  if ((exponent > 0 && *point > INT64_MAX - exponent) ||
      (exponent < 0 && *point < INT64_MIN - exponent))
    return 1;

  *point += exponent;
  return 0;
}

/* Convert significant decimal digits to microseconds, rounding ties up.
 *
 * On success, the rounded duration is returned.
 * On overflow or a duration below half a microsecond, 0 is returned. */
static uint64_t
rounded_usecs (const uint8_t *digits, int64_t point) {
  uint64_t usecs = 0;
  int i = 0;

  if (point < -USEC_DECIMAL_PLACES || point > UINT64_DECIMAL_DIGITS - USEC_DECIMAL_PLACES)
    return 0;

  point += USEC_DECIMAL_PLACES;
  for (i = 0; i < point; ++i) {
    if (usecs > (UINT64_MAX - digits[i]) / DECIMAL_RADIX)
      return 0;
    usecs = usecs * DECIMAL_RADIX + digits[i];
  }

  if (digits[i] < DECIMAL_ROUND_UP)
    return usecs;
  return usecs == UINT64_MAX ? 0 : usecs + 1;
}

/* Parse a decimal duration without rounding through a binary floating point
 * value. The unit is given as a power of ten of a second, e.g., -3 for
 * milliseconds.
 *
 * On success, the duration rounded to the nearest microsecond is returned.
 * On a malformed, signed or unrepresentable duration, 0 is returned. */
static uint64_t
parse_decimal_to_usecs (const char *str, int unit) {
  uint8_t digits[UINT64_DECIMAL_DIGITS + 1] = { 0 };
  size_t count = 0;
  int64_t point = unit;
  int fractional = 0;

  for (; *str; ++str) {
    if (*str == '.' && !fractional) {
      fractional = 1;
      continue;
    }
    if (!isdigit ((unsigned char) *str))
      break;

    /* The point is relative to the first significant digit. */
    if (!count && *str == '0') {
      if (fractional)
        --point;
      continue;
    }
    if (!fractional)
      ++point;

    /* Keep one rounding digit and still validate the rest of the token. */
    if (count < sizeof digits)
      digits[count++] = *str - '0';
  }

  if (!count || (*str && apply_exponent (str, &point)))
    return 0;

  return rounded_usecs (digits, point);
}

/* Parse decimal seconds.
 *
 * On success, the duration rounded to the nearest microsecond is returned.
 * On a malformed, signed or unrepresentable duration, 0 is returned. */
uint64_t
parse_secs_to_usecs (const char *str) {
  return parse_decimal_to_usecs (str, 0);
}

/* Parse decimal milliseconds.
 *
 * On success, the duration rounded to the nearest microsecond is returned.
 * On a malformed, signed or unrepresentable duration, 0 is returned. */
uint64_t
parse_millis_to_usecs (const char *str) {
  return parse_decimal_to_usecs (str, -3);
}

/* Checks if the given string is within the given array.
 *
 * If not found, -1 is returned.
 * If found, the key for needle in the array is returned. */
int
str_inarray (const char *s, const char *arr[], int size) {
  int i;
  for (i = 0; i < size; i++) {
    if (strcmp (arr[i], s) == 0)
      return i;
  }
  return -1;
}

/* Strip whitespace from the beginning of a string.
 *
 * On success, a string with whitespace stripped from the beginning of
 * the string is returned. */
char *
ltrim (char *s) {
  char *begin = s;

  while (isspace ((unsigned char) *begin))
    ++begin;
  memmove (s, begin, strlen (begin) + 1);

  return s;
}

/* Strip whitespace from the end of a string.
 *
 * On success, a string with whitespace stripped from the end of the
 * string is returned. */
char *
rtrim (char *s) {
  char *end = s + strlen (s);

  while ((end != s) && isspace ((unsigned char) *(end - 1)))
    --end;
  *end = '\0';

  return s;
}

/* Strip whitespace from the beginning and end of the string.
 *
 * On success, the trimmed string is returned. */
char *
trim_str (char *str) {
  return rtrim (ltrim (str));
}

/* Convert the file size in bytes to a human-readable format.
 *
 * On error, the original size of the string in bytes is returned.
 * On success, the file size in a human-readable format is returned. */
char *
filesize_str (unsigned long long log_size) {
  char *size = xmalloc (sizeof (char) * 12);
  if (log_size >= (1ULL << 50))
    snprintf (size, 12, "%.2f PiB", (double) (log_size) / PIB (1ULL));
  else if (log_size >= (1ULL << 40))
    snprintf (size, 12, "%.2f TiB", (double) (log_size) / TIB (1ULL));
  else if (log_size >= (1ULL << 30))
    snprintf (size, 12, "%.2f GiB", (double) (log_size) / GIB (1ULL));
  else if (log_size >= (1ULL << 20))
    snprintf (size, 12, "%.2f MiB", (double) (log_size) / MIB (1ULL));
  else if (log_size >= (1ULL << 10))
    snprintf (size, 12, "%.2f KiB", (double) (log_size) / KIB (1ULL));
  else
    snprintf (size, 12, "%.1f   B", (double) (log_size));

  return size;
}

/* Convert microseconds to a human-readable format.
 *
 * On error, a malloc'd string in microseconds is returned.
 * On success, the time in a human-readable format is returned. */
char *
usecs_to_str (unsigned long long usec) {
  char *size = xmalloc (sizeof (char) * 11);
  if (usec >= DAY)
    snprintf (size, 11, "%.2f  d", (double) (usec) / DAY);
  else if (usec >= HOUR)
    snprintf (size, 11, "%.2f hr", (double) (usec) / HOUR);
  else if (usec >= MINS)
    snprintf (size, 11, "%.2f mn", (double) (usec) / MINS);
  else if (usec >= SECS)
    snprintf (size, 11, "%.2f  s", (double) (usec) / SECS);
  else if (usec >= MILS)
    snprintf (size, 11, "%.2f ms", (double) (usec) / MILS);
  else
    snprintf (size, 11, "%.2f us", (double) (usec));

  return size;
}

/* Convert the given int to a string with the ability to add some
 * padding.
 *
 * On success, the given number as a string is returned. */
char *
int2str (int d, int width) {
  char *s = xmalloc (snprintf (NULL, 0, "%*d", width, d) + 1);
  sprintf (s, "%*d", width, d);

  return s;
}

/* Convert the given uint32_t to a string with the ability to add some
 * padding.
 *
 * On success, the given number as a string is returned. */
char *
u322str (uint32_t d, int width) {
  char *s = xmalloc (snprintf (NULL, 0, "%*u", width, d) + 1);
  sprintf (s, "%*u", width, d);

  return s;
}

/* Convert the given uint64_t to a string with the ability to add some
 * padding.
 *
 * On success, the given number as a string is returned. */
char *
u642str (uint64_t d, int width) {
  char *s = xmalloc (snprintf (NULL, 0, "%*" PRIu64, width, d) + 1);
  sprintf (s, "%*" PRIu64, width, d);

  return s;
}

/* Format a count with visible thousands separators.
 *
 * On success, an allocated decimal string is returned.
 * On allocation failure, the process terminates. */
char *
u64_to_grouped_str (uint64_t count) {
  char digits[UINT64_DECIMAL_DIGITS + 1] = { 0 }, grouped[UINT64_GROUPED_DIGITS + 1] = { 0 };
  size_t i = 0, pos = 0, length = 0;

  snprintf (digits, sizeof (digits), "%" PRIu64, count);
  length = strlen (digits);
  for (i = 0; i < length; i++) {
    if (i && (length - i) % DECIMAL_DIGIT_GROUP == 0)
      grouped[pos++] = ',';
    grouped[pos++] = digits[i];
  }

  return xstrdup (grouped);
}

/* Format an unsigned fixed-point value using a power-of-ten scale.
 *
 * On success, the allocated decimal string is returned.
 * On failure, NULL is returned when the scale is zero or not a power of ten. */
char *
u64_to_scaled_str (uint64_t value, uint64_t scale) {
  char fraction_buf[UINT64_DECIMAL_DIGITS + 1] = { 0 };
  char *str = NULL;
  int precision = 0;
  size_t fraction_len = 0, len = 0, offset = 0, padding = 0;
  uint64_t divisor = 0, fraction = 0, whole = 0;

  if (scale == 0)
    return NULL;

  for (divisor = scale; divisor > 1; divisor /= 10) {
    if (divisor % 10 != 0)
      return NULL;
    precision++;
  }

  whole = value / scale;
  if (precision == 0)
    return u642str (whole, 0);

  fraction = value % scale;
  snprintf (fraction_buf, sizeof fraction_buf, "%" PRIu64, fraction);
  fraction_len = strlen (fraction_buf);
  padding = (size_t) precision - fraction_len;
  len = snprintf (NULL, 0, "%" PRIu64, whole) + 1 + (size_t) precision + 1;
  str = xmalloc (len);
  offset = snprintf (str, len, "%" PRIu64 ".", whole);
  memset (str + offset, '0', padding);
  memcpy (str + offset + padding, fraction_buf, fraction_len + 1);

  return str;
}

/* Decodes the given URL-encoded string.
 *
 * On success, the decoded string is assigned to the output buffer. */
#define B16TOD(x) (((x) >= '0' && (x) <= '9') ? ((x) - '0') : (toupper((unsigned char) (x)) - 'A' + 10))
void
decode_hex (char *url, char *out, int decode_plus) {
  char *ptr;
  const char *c;
  for (c = url, ptr = out; *c; c++) {
    if (*c != '%' || !isxdigit ((unsigned char) c[1]) || !isxdigit ((unsigned char) c[2])) {
      if (decode_plus && *c == '+') {
        *ptr++ = ' ';
      } else {
        *ptr++ = *c;
      }
    } else {
      *ptr++ = (char) ((B16TOD (c[1]) * 16) + (B16TOD (c[2])));
      c += 2;
    }
  }
  *ptr = 0;
}

/* Convert the given float to a string with the ability to add some
 * padding.
 *
 * On success, the given number as a string is returned. */
char *
float2str (float d, int width) {
  char *s = xmalloc (snprintf (NULL, 0, "%*.2f", width, d) + 1);
  sprintf (s, "%*.2f", width, d);

  return s;
}

int
ptr2int (char *ptr) {
  char *sEnd = NULL;
  int value = -1;

  errno = 0;
  value = strtol (ptr, &sEnd, 10);
  if (ptr == sEnd || *sEnd != '\0' || errno == ERANGE) {
    LOG_DEBUG (("Invalid parse of integer value from pointer. \n"));
    return -1;
  }

  return value;
}

int
str2int (const char *date) {
  char *sEnd = NULL;
  int d = 0;

  errno = 0;
  d = strtol (date, &sEnd, 10);
  if (date == sEnd || *sEnd != '\0' || errno == ERANGE)
    return -1;
  return d;
}

/* Determine the length of an integer (number of digits).
 *
 * On success, the length of the number is returned. */
int
intlen (uint64_t num) {
  int l = 1;
  while (num > 9) {
    l++;
    num /= 10;
  }

  return l;
}

/* Allocate a new string and fill it with the given character.
 *
 * On success, the newly allocated string is returned. */
char *
char_repeat (int n, char c) {
  char *dest = xmalloc (n + 1);
  memset (dest, c, n);
  dest[n] = '\0';

  return dest;
}

/* Replace all occurrences of the given char with the replacement
 * char.
 *
 * On error the original string is returned.
 * On success, a string with the replaced values is returned. */
char *
char_replace (char *str, char o, char n) {
  char *p = str;

  if (str == NULL || *str == '\0')
    return str;

  while ((p = strchr (p, o)) != NULL)
    *p++ = n;

  return str;
}

/* Remove all occurrences of a new line.
 *
 * On success, a string with the replaced new lines is returned. */
void
strip_newlines (char *str) {
  char *src, *dst;
  for (src = dst = str; *src != '\0'; src++) {
    *dst = *src;
    if (*dst != '\r' && *dst != '\n')
      dst++;
  }
  *dst = '\0';
}

/* Strip blanks from a string.
 *
 * On success, a string without whitespace is returned. */
char *
deblank (char *str) {
  char *out = str, *put = str;

  for (; *str != '\0'; ++str) {
    if (*str != ' ')
      *put++ = *str;
  }
  *put = '\0';

  return out;
}

/* Make a string uppercase.
 *
 * On error the original string is returned.
 * On success, the uppercased string is returned. */
char *
strtoupper (char *str) {
  char *p = str;
  if (str == NULL || *str == '\0')
    return str;

  while (*p != '\0') {
    *p = toupper ((unsigned char) *p);
    p++;
  }

  return str;
}

/* Left-pad a string with n amount of spaces.
 *
 * On success, a left-padded string is returned. */
char *
left_pad_str (const char *s, int indent) {
  char *buf = NULL;

  indent = strlen (s) + indent;
  buf = xmalloc (snprintf (NULL, 0, "%*s", indent, s) + 1);
  sprintf (buf, "%*s", indent, s);

  return buf;
}

/* Append the source string to destination and reallocates and
 * updating the destination buffer appropriately. */
size_t
append_str (char **dest, const char *src) {
  size_t curlen = strlen (*dest);
  size_t srclen = strlen (src);
  size_t newlen = curlen + srclen;

  char *str = xrealloc (*dest, newlen + 1);
  memcpy (str + curlen, src, srclen + 1);
  *dest = str;

  return newlen;
}

/* Escapes the special characters, e.g., '\n', '\r', '\t', '\'
 * in the string source by inserting a '\' before them.
 *
 * On error NULL is returned.
 * On success the escaped string is returned */
char *
escape_str (const char *src) {
  char *dest, *q;
  const unsigned char *p;

  if (src == NULL || *src == '\0')
    return NULL;

  p = (const unsigned char *) src;
  q = dest = xmalloc (strlen (src) * 4 + 1);

  while (*p) {
    switch (*p) {
    case '\\':
      *q++ = '\\';
      *q++ = '\\';
      break;
    case '\n':
      *q++ = '\\';
      *q++ = 'n';
      break;
    case '\r':
      *q++ = '\\';
      *q++ = 'r';
      break;
    case '\t':
      *q++ = '\\';
      *q++ = 't';
      break;
    default:
      /* not ASCII */
      if ((*p < ' ') || (*p >= 0177)) {
        *q++ = '\\';
        *q++ = '0' + (((*p) >> 6) & 07);
        *q++ = '0' + (((*p) >> 3) & 07);
        *q++ = '0' + ((*p) & 07);
      } else
        *q++ = *p;
      break;
    }
    p++;
  }
  *q = 0;
  return dest;
}

/* Get an unescaped malloc'd string
 *
 * On error NULL is returned.
 * On success the unescaped string is returned */
char *
unescape_str (const char *src) {
  char *dest, *q;
  const char *p = src;

  if (src == NULL || *src == '\0')
    return NULL;

  dest = xmalloc (strlen (src) + 1);
  q = dest;

  while (*p) {
    if (*p == '\\') {
      p++;
      switch (*p) {
      case '\0':
        /* warning... */
        goto out;
      case 'n':
        *q++ = '\n';
        break;
      case 'r':
        *q++ = '\r';
        break;
      case 't':
        *q++ = '\t';
        break;
      default:
        *q++ = *p;
        break;
      }
    } else
      *q++ = *p;
    p++;
  }
out:
  *q = 0;

  return dest;
}

int
is_writable_path (const char *path) {
  char *copy = NULL, *dir_path = NULL;
  char dir_path_copy[PATH_MAX] = { 0 };
  int result = 0;

  if (path == NULL) {
    fprintf (stderr, "Path is NULL\n");
    return 0;
  }

  /* Make a copy of the path because dirname might modify it */
  copy = strdup (path);
  if (copy == NULL) {
    fprintf (stderr, "Memory allocation failed\n");
    return 0;
  }

  /* Get the directory part of the path */
  dir_path = dirname (copy);
  snprintf (dir_path_copy, sizeof (dir_path_copy), "%s", dir_path);

  /* Check if the directory is writable */
  result = access (dir_path, W_OK);
  free (copy);

  if (result == 0) {
    /* Directory exists and is writable */
    return 1;
  }

  switch (errno) {
  case ENOENT:
    fprintf (stderr, "Directory does not exist: %s\n", dir_path_copy);
    break;
  case EACCES:
    fprintf (stderr, "No write permission for directory: %s\n", dir_path_copy);
    break;
  case EROFS:
    fprintf (stderr, "Directory is on a read-only file system: %s\n", dir_path_copy);
    break;
  default:
    fprintf (stderr, "Unknown error (errno %d) for directory: %s\n", errno, dir_path_copy);
    break;
  }

  return 0;
}
