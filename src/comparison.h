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

#ifndef COMPARISON_H_INCLUDED
#define COMPARISON_H_INCLUDED

#include <stddef.h>
#include <stdint.h>

/* Retain both comparison periods and the current partial calendar date. */
#define COMPARISON_MAX_DAYS 30
#define COMPARISON_MAX_HISTORY_DAYS (2 * COMPARISON_MAX_DAYS + 1)
#define COMPARISON_BUCKET_MINUTES 5
#define COMPARISON_HOUR_BUCKETS (60 / COMPARISON_BUCKET_MINUTES)
#define COMPARISON_DAY_BUCKETS (24 * COMPARISON_HOUR_BUCKETS)
/* Completed periods plus the current hour/day need at most 48 chart points:
 * 36 + 12 for 3d, or 24 + 24 for 1d. Retained history is unchanged. */
#define COMPARISON_MAX_POINTS 48
#define COMPARISON_WINDOW_COUNT 9
#define COMPARISON_DATE_LEN 24
#define COMPARISON_STORE_FILE "COMPARISON_V1.db"

typedef enum GComparisonMetric_ {
  COMPARISON_REQUESTS,
  COMPARISON_BANDWIDTH,
  COMPARISON_STATIC,
  COMPARISON_ERRORS,
  COMPARISON_ANALYZED,
  COMPARISON_VISITORS,
  COMPARISON_URLS,
  COMPARISON_STATIC_FILES,
  COMPARISON_NOT_FOUND,
  COMPARISON_REFERRERS,
  COMPARISON_METRICS
} GComparisonMetric;

/* Numeric activity precedes the exact distinct metrics in the metric list. */
#define COMPARISON_ACTIVITY_METRICS COMPARISON_VISITORS
#define COMPARISON_METRIC_BIT(metric) (1u << (metric))
#define COMPARISON_DISTINCT_METRICS (COMPARISON_METRICS - COMPARISON_URLS)
#define COMPARISON_MEMBERSHIP_METRICS (COMPARISON_METRICS - COMPARISON_VISITORS)

typedef struct GComparisonBucket_ {
  uint64_t stamp;
  uint64_t values[COMPARISON_ACTIVITY_METRICS];
} GComparisonBucket;

typedef struct GComparisonStore_ {
  uint64_t first, last;
  int incomplete_http_errors;
  size_t capacity;
  GComparisonBucket *buckets;
} GComparisonStore;

/* Membership tables are private to comparison-recent.c. */
typedef struct GComparisonRecent_ GComparisonRecent;

typedef struct GComparison_ {
  uint32_t anchor, first;
  const GComparisonStore *activity;
  const GComparisonRecent *recent;
} GComparison;

typedef struct GComparisonSeries_ {
  size_t count;
  uint64_t current[COMPARISON_MAX_POINTS], previous[COMPARISON_MAX_POINTS];
} GComparisonSeries;

typedef struct GComparisonWindow_ {
  char current_start[COMPARISON_DATE_LEN], current_end[COMPARISON_DATE_LEN];
  char previous_start[COMPARISON_DATE_LEN], previous_end[COMPARISON_DATE_LEN];
  unsigned metrics;
  unsigned interval_minutes;
  size_t completed_points, live_points;
  uint64_t current[COMPARISON_METRICS], previous[COMPARISON_METRICS];
  GComparisonSeries series[COMPARISON_METRICS];
} GComparisonWindow;

struct GLogItem_;
int comparison_parse_window (const char *value);
const char *comparison_window_name (int index);
int comparison_next_window (int index, int direction);
int comparison_metric_enabled (GComparisonMetric metric);
const char *comparison_metric_key (GComparisonMetric metric);
uint64_t comparison_total (GComparisonMetric metric);
void comparison_restore_counters (void);
uint32_t comparison_bucket_date (uint64_t stamp);
unsigned comparison_history_days (void);
uint64_t comparison_history_start (uint64_t latest);
void comparison_init_store (GComparisonStore *store);
uint64_t comparison_record (const struct GLogItem_ *logitem);
void comparison_snapshot (GComparison *snapshot);
int comparison_window (const GComparison *snapshot, int index, GComparisonWindow *window);
int comparison_live_window (const GComparison *snapshot, int index, GComparisonWindow *window);

#endif
