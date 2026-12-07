/**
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

#ifndef COMPARISON_RECENT_H_INCLUDED
#define COMPARISON_RECENT_H_INCLUDED

#include "commons.h"
#include "comparison.h"

#define COMPARISON_RECENT_FILE "COMPARISON_DISTINCT_V1.db"

typedef struct GComparisonInterval_ {
  uint64_t start, length;
  size_t points, live_points;
} GComparisonInterval;

void comparison_recent_advance (uint64_t stamp);
void comparison_recent_record (GModule module, uint32_t identity, uint64_t stamp);
void comparison_recent_remove (uint32_t date);
void comparison_recent_free (GComparisonRecent *recent);
int comparison_recent_window (const GComparisonRecent *recent, const GComparisonInterval *interval,
                              GComparisonWindow *window);
struct tpl_node;
struct tpl_node *comparison_recent_pack (void);
int comparison_recent_restore (const char *path);

#endif
