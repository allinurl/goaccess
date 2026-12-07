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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "comparison.h"
#include "comparison-recent.h"
#include "gkhash.h"
#include "settings.h"
#include "ui.h"
#include "util.h"
#include "xmalloc.h"

/* Persist exact HTTP error totals and flag dates with unknowable statuses. */
#define COMPARISON_ERROR_COUNT "http_errors"
#define COMPARISON_ERROR_INCOMPLETE "http_errors_incomplete"

/* Authoritative per-date counters verify that bucket history has no missing input. */
typedef struct GComparisonDay_ {
  uint32_t date;
  int available;
  uint64_t values[COMPARISON_ACTIVITY_METRICS];
} GComparisonDay;

/* Samples divide a calendar day, keeping exact sample unions within one date.
 * Hourly presets use 5/10/20-minute samples; daily presets use 1/2/6/12/24 hours. */
static const struct {
  const char *option;
  unsigned days, hours, points;
} comparison_windows[COMPARISON_WINDOW_COUNT] = {
  {"off", 0, 0, 0}, {"1h", 0, 1, 12}, {"6h", 0, 6, 36}, {"12h", 0, 12, 36},
  {"1d", 1, 0, 24}, {"3d", 3, 0, 36}, {"7d", 7, 0, 28}, {"14d", 14, 0, 28}, {"30d", 30, 0, 30}
};

static const GModule distinct_modules[COMPARISON_DISTINCT_METRICS] = {
  REQUESTS, REQUESTS_STATIC, NOT_FOUND, REFERRERS
};

/* Parse a supported comparison preset.
 *
 * On success, its index is returned, including zero for off.
 * On failure, -1 is returned. */
int
comparison_parse_window (const char *value) {
  int i = 0;

  for (i = 0; i < COMPARISON_WINDOW_COUNT; i++)
    if (!strcmp (value, comparison_windows[i].option))
      return i;

  return -1;
}

/* Get a preset's command-line name.
 *
 * On success, the preset name is returned.
 * On failure, "off" is returned. */
const char *
comparison_window_name (int index) {
  return index >= 0 && index < COMPARISON_WINDOW_COUNT ? comparison_windows[index].option : "off";
}

/* Cycle the terminal selection through the supported presets.
 *
 * On success, the next preset index is returned.
 * On failure, zero is returned to disable comparisons. */
int
comparison_next_window (int index, int direction) {
  int count = conf.compare_max_window + 1;

  if (index < 0 || index >= count)
    return 0;

  return (index + (direction < 0 ? count - 1 : 1)) % count;
}

/* Find an enabled panel whose hit counter includes every analyzed request.
 *
 * On success, the panel is returned.
 * If all such panels are disabled, TOTAL_MODULES is returned. */
static GModule
analyzed_requests_panel (void) {
  const GModule panels[] = {VISITORS, HOSTS, STATUS_CODES, VISIT_TIMES};
  size_t i = 0;

  for (i = 0; i < ARRAY_SIZE (panels); i++)
    if (ht_module_is_initialized (panels[i]))
      return panels[i];

  return TOTAL_MODULES;
}

/* Check whether an overall metric has usable comparison data.
 *
 * On success, non-zero is returned.
 * On failure, zero is returned. */
int
comparison_metric_enabled (GComparisonMetric metric) {
  GKDB *db = get_db_instance (DB_INSTANCE);

  if (metric >= COMPARISON_URLS && metric < COMPARISON_METRICS)
    return ht_module_is_initialized (distinct_modules[metric - COMPARISON_URLS]);
  if (metric == COMPARISON_VISITORS)
    return ht_module_is_initialized (VISITORS);
  if (metric == COMPARISON_BANDWIDTH)
    return conf.bandwidth;
  if (metric == COMPARISON_STATIC)
    return ht_module_is_initialized (REQUESTS_STATIC);
  if (metric == COMPARISON_ERRORS)
    return ht_module_is_initialized (STATUS_CODES) && !db->comparison.incomplete_http_errors;
  if (metric == COMPARISON_ANALYZED)
    return analyzed_requests_panel () != TOTAL_MODULES;

  return metric == COMPARISON_REQUESTS;
}

/* Get the overall JSON key for a comparison metric.
 *
 * On success, the metric key is returned.
 * On failure, NULL is returned. */
const char *
comparison_metric_key (GComparisonMetric metric) {
  static const char *const keys[] = {
    OVERALL_VALID, OVERALL_BANDWIDTH, OVERALL_STATIC_REQUESTS, OVERALL_HTTP_ERRORS, OVERALL_ANALYZED, OVERALL_VISITORS,
    OVERALL_FILES, OVERALL_STATIC, OVERALL_NOTFOUND, OVERALL_REF
  };

  return metric >= 0 && metric < COMPARISON_METRICS ? keys[metric] : NULL;
}

/* Recover a legacy day's known HTTP error count, detecting ambiguous rows.
 *
 * On success, the count is returned and unknown rows are reported separately.
 * On failure or without status data, zero is returned. */
static uint64_t
legacy_http_errors (uint32_t date, int *unknown) {
  khash_t (is32) *data = get_hash (STATUS_CODES, date, MTRC_DATAMAP);
  khash_t (imtv) *metrics = get_hash (STATUS_CODES, date, MTRC_METRICS);
  const GKMetricVals *values = NULL;
  const char *label = NULL;
  khint_t k = 0;
  uint64_t total = 0;

  if (!data || !metrics)
    return 0;

  for (k = kh_begin (data); k != kh_end (data); k++) {
    if (!kh_exist (data, k))
      continue;

    label = kh_val (data, k);
    if (label && !strcmp (label, "Unknown"))
      *unknown = 1;
    if (!label || (label[0] != '4' && label[0] != '5'))
      continue;

    values = get_imtv (metrics, kh_key (data, k));
    if (values)
      total += values->hits;
  }

  return total;
}

/* Backfill dated error counters from legacy panels without guessing unknown codes. */
void
comparison_restore_counters (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);

  khash_t (igkh) *dates = get_hdb (db, MTRC_DATES);
  khash_t (su64) *meta = NULL;
  khint_t k = 0;
  uint64_t count = 0;
  int unknown = 0;

  db->comparison.incomplete_http_errors = 0;

  if (!dates || !ht_module_is_initialized (STATUS_CODES))
    return;

  for (k = kh_begin (dates); k != kh_end (dates); k++) {
    if (!kh_exist (dates, k))
      continue;

    meta = get_hash (STATUS_CODES, kh_key (dates, k), MTRC_METADATA);
    if (!meta)
      continue;

    if (kh_get (su64, meta, COMPARISON_ERROR_COUNT) == kh_end (meta)) {
      unknown = 0;
      count = legacy_http_errors (kh_key (dates, k), &unknown);
      inc_su64 (meta, COMPARISON_ERROR_COUNT, count);

      if (unknown)
        inc_su64 (meta, COMPARISON_ERROR_INCOMPLETE, 1);
    }

    if (get_su64 (meta, COMPARISON_ERROR_INCOMPLETE))
      db->comparison.incomplete_http_errors = 1;
  }
}

/* Get activity card totals from retained panel counters.
 *
 * On success, the request count is returned.
 * On failure or for an unsupported metric, zero is returned. */
uint64_t
comparison_total (GComparisonMetric metric) {
  if (!comparison_metric_enabled (metric))
    return 0;
  if (metric == COMPARISON_STATIC)
    return ht_get_meta_data (REQUESTS_STATIC, "hits");
  if (metric == COMPARISON_ERRORS)
    return ht_get_meta_data (STATUS_CODES, COMPARISON_ERROR_COUNT);
  if (metric == COMPARISON_ANALYZED)
    return ht_get_meta_data (analyzed_requests_panel (), "hits");

  return 0;
}

/* Count Gregorian days before a year.
 *
 * On success, the day count is returned.
 * On failure for year zero, zero is returned. */
static uint64_t
days_before_year (unsigned year) {
  if (!year)
    return 0;

  year--;
  return (uint64_t) year * 365 + year / 4 - year / 100 + year / 400;
}

/* Convert a calendar date to a one-based ordinal without timezone arithmetic.
 *
 * On success, its ordinal is returned.
 * On failure, zero is returned. */
static uint64_t
date_ordinal (uint32_t date) {
  static const unsigned before_month[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
  unsigned year = date / 10000, month = date / 100 % 100, day = date % 100;
  unsigned leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);

  if (!year || year > 9999 || !month || month > 12 || !day || day > 31)
    return 0;

  return days_before_year (year) + before_month[month - 1] + (month > 2 && leap) + day;
}

/* Convert an ordinal back to a calendar date.
 *
 * On success, its YYYYMMDD date is returned.
 * On failure, zero is returned. */
static uint32_t
ordinal_date (uint64_t ordinal) {
  static const unsigned month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  unsigned low = 1, high = 10000, middle = 0, month = 1, count = 0, leap = 0;

  if (!ordinal || ordinal > days_before_year (high))
    return 0;

  while (low + 1 < high) {
    middle = (low + high) / 2;
    if (days_before_year (middle) < ordinal)
      low = middle;
    else
      high = middle;
  }

  ordinal -= days_before_year (low);
  leap = low % 4 == 0 && (low % 100 != 0 || low % 400 == 0);

  while (month < 12) {
    count = month_days[month - 1] + (month == 2 && leap);
    if (ordinal <= count)
      break;

    ordinal -= count;
    month++;
  }

  return low * 10000 + month * 100 + ordinal;
}

/* Convert a five-minute stamp into its calendar date.
 *
 * On success, a YYYYMMDD date is returned.
 * On an invalid stamp, zero is returned. */
uint32_t
comparison_bucket_date (uint64_t stamp) {
  return ordinal_date (stamp / COMPARISON_DAY_BUCKETS);
}

/* Get the configured period length in five-minute buckets.
 *
 * On success, the period length is returned.
 * With comparisons disabled, zero is returned. */
static uint64_t
comparison_limit_length (void) {
  int index = conf.compare_max_window;

  return comparison_windows[index].days * COMPARISON_DAY_BUCKETS +
    comparison_windows[index].hours * COMPARISON_HOUR_BUCKETS;
}

/* Size the calendar partitions needed for both periods and a partial boundary date.
 *
 * On success, the retained date capacity is returned.
 * With comparisons disabled, zero is returned. */
unsigned
comparison_history_days (void) {
  uint64_t length = comparison_limit_length ();

  return length ? (2 * length + COMPARISON_DAY_BUCKETS - 1) / COMPARISON_DAY_BUCKETS + 1 : 0;
}

/* Find the oldest bucket still needed by the configured comparison limit.
 *
 * On success, the inclusive lower boundary is returned.
 * Before enough history exists, zero is returned. */
uint64_t
comparison_history_start (uint64_t latest) {
  uint64_t length = 2 * comparison_limit_length ();
  unsigned unit = comparison_windows[conf.compare_max_window].days ? COMPARISON_DAY_BUCKETS : COMPARISON_HOUR_BUCKETS;

  latest = latest / unit * unit;
  return latest > length ? latest - length : 0;
}

/* Allocate numeric history once, only when comparison tracking is enabled. */
void
comparison_init_store (GComparisonStore *store) {
  if (store->capacity || !conf.compare_max_window)
    return;

  store->capacity = (size_t) comparison_history_days () * COMPARISON_DAY_BUCKETS;
  store->buckets = xcalloc (store->capacity, sizeof (*store->buckets));
}

/* Record numeric activity before panel keys mutate the request's time fields.
 *
 * On success, the request's five-minute stamp is returned.
 * With tracking disabled or an absent/invalid timestamp, zero is returned. */
uint64_t
comparison_record (const struct GLogItem_ *logitem) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  GComparisonStore *store = &db->comparison;
  GComparisonBucket *bucket = NULL;
  int error = logitem->status >= 400 && logitem->status < 600;
  uint64_t ordinal = 0, stamp = 0;
  unsigned hour = 0, minute = 0;

  ht_insert_meta_data (STATUS_CODES, logitem->numdate, COMPARISON_ERROR_COUNT, error);

  if (logitem->status < 0) {
    ht_insert_meta_data (STATUS_CODES, logitem->numdate, COMPARISON_ERROR_INCOMPLETE, 1);
    store->incomplete_http_errors = 1;
  }
  if (!conf.compare_max_window || !(ordinal = date_ordinal (logitem->numdate)))
    return 0;

  if (logitem->time && strlen (logitem->time) >= 5) {
    hour = (logitem->time[0] - '0') * 10 + logitem->time[1] - '0';
    minute = (logitem->time[3] - '0') * 10 + logitem->time[4] - '0';
    if (hour < 24 && minute < 60)
      stamp = ordinal * COMPARISON_DAY_BUCKETS + hour * COMPARISON_HOUR_BUCKETS + minute / COMPARISON_BUCKET_MINUTES;
  }

  comparison_recent_advance (stamp ? stamp : ordinal * COMPARISON_DAY_BUCKETS);

  if (!stamp)
    return 0;

  comparison_init_store (store);
  if (!store->first || stamp < store->first)
    store->first = stamp;
  if (stamp > store->last)
    store->last = stamp;
  if (store->last / COMPARISON_DAY_BUCKETS - ordinal >= comparison_history_days ())
    return 0;

  bucket = &store->buckets[stamp % store->capacity];
  if (bucket->stamp != stamp) {
    memset (bucket, 0, sizeof (*bucket));
    bucket->stamp = stamp;
  }

  bucket->values[COMPARISON_REQUESTS] += logitem->ignorelevel != IGNORE_LEVEL_REQ;
  bucket->values[COMPARISON_BANDWIDTH] += logitem->resp_size;
  bucket->values[COMPARISON_STATIC] += logitem->is_static && !logitem->is_404;
  bucket->values[COMPARISON_ERRORS] += error;
  bucket->values[COMPARISON_ANALYZED]++;
  return stamp;
}

/* Read a day's existing numeric counters without allocating storage. */
static void
read_comparison_day (GComparisonDay *day) {
  khash_t (ii32) *valid = NULL;
  khash_t (iu64) *bandwidth = NULL;
  khash_t (su64) *statics = NULL, *status = NULL, *analyzed = NULL;
  GModule panel = analyzed_requests_panel ();

  /* An absent date is unknown, not zero activity. */
  if (!day->date)
    return;

  valid = get_hash (-1, day->date, MTRC_CNT_VALID);
  if (!valid)
    return;

  bandwidth = get_hash (-1, day->date, MTRC_CNT_BW);
  statics = get_hash (REQUESTS_STATIC, day->date, MTRC_METADATA);
  status = get_hash (STATUS_CODES, day->date, MTRC_METADATA);
  if (panel != TOTAL_MODULES)
    analyzed = get_hash (panel, day->date, MTRC_METADATA);

  day->values[COMPARISON_REQUESTS] = get_ii32 (valid, 1);
  day->values[COMPARISON_BANDWIDTH] = bandwidth ? get_iu64 (bandwidth, 1) : 0;
  day->values[COMPARISON_STATIC] = statics ? get_su64 (statics, "hits") : 0;
  day->values[COMPARISON_ERRORS] = status ? get_su64 (status, COMPARISON_ERROR_COUNT) : 0;
  day->values[COMPARISON_ANALYZED] = analyzed ? get_su64 (analyzed, "hits") : 0;
  day->available = 1;
}

/* Borrow comparison history and find the report's retained calendar boundaries. */
void
comparison_snapshot (GComparison *snapshot) {
  GKDB *db = get_db_instance (DB_INSTANCE);

  khash_t (igkh) *dates = get_hdb (db, MTRC_DATES);
  khint_t k = 0;
  uint32_t date = 0;

  memset (snapshot, 0, sizeof (*snapshot));
  snapshot->activity = &db->comparison;
  snapshot->recent = db->comparison_recent;

  if (!dates || !conf.compare_max_window)
    return;

  for (k = kh_begin (dates); k != kh_end (dates); k++) {
    if (!kh_exist (dates, k))
      continue;

    date = kh_key (dates, k);
    if (!snapshot->first || date < snapshot->first)
      snapshot->first = date;
    if (date > snapshot->anchor)
      snapshot->anchor = date;
  }
}

/* Format a calendar bucket boundary for display without converting timezones. */
static void
format_boundary (char out[COMPARISON_DATE_LEN], uint64_t stamp, int hourly) {
  uint32_t date = ordinal_date (stamp / COMPARISON_DAY_BUCKETS);
  unsigned minute = stamp % COMPARISON_DAY_BUCKETS * COMPARISON_BUCKET_MINUTES;

  if (hourly)
    snprintf (out, COMPARISON_DATE_LEN, "%04u-%02u-%02u %02u:%02u",
              date / 10000, date / 100 % 100, date % 100, minute / 60, minute % 60);
  else
    snprintf (out, COMPARISON_DATE_LEN, "%04u-%02u-%02u", date / 10000, date / 100 % 100, date % 100);
}

/* Verify that recent counters cover the whole retained date, including restores.
 *
 * On success, non-zero is returned.
 * On missing or partial recent history, zero is returned. */
static int
activity_day_complete (const GComparisonStore *store, uint64_t ordinal) {
  GComparisonDay day = { 0 };
  const GComparisonBucket *bucket = NULL;
  uint64_t totals[COMPARISON_ACTIVITY_METRICS] = { 0 };
  uint64_t start = ordinal * COMPARISON_DAY_BUCKETS, stamp = 0;
  int metric = 0;

  day.date = ordinal_date (ordinal);
  read_comparison_day (&day);
  if (!day.available)
    return 0;

  for (stamp = start; stamp < start + COMPARISON_DAY_BUCKETS; stamp++) {
    bucket = &store->buckets[stamp % store->capacity];
    if (bucket->stamp != stamp)
      continue;

    for (metric = 0; metric < COMPARISON_ACTIVITY_METRICS; metric++)
      totals[metric] += bucket->values[metric];
  }

  for (metric = 0; metric < COMPARISON_ACTIVITY_METRICS; metric++)
    if (comparison_metric_enabled (metric) && totals[metric] != day.values[metric])
      return 0;

  return 1;
}

/* Check whether the recent ring covers an interval with retained dates.
 *
 * On success, non-zero is returned.
 * On failure, zero is returned. */
static int
activity_available (const GComparison *snapshot, uint64_t start, uint64_t end) {
  const GComparisonStore *store = snapshot->activity;
  uint64_t day = 0;

  if (!store || !store->capacity || !store->last || start <= store->first || end > store->last + 1 || start >= end)
    return 0;
  if (store->last / COMPARISON_DAY_BUCKETS - start / COMPARISON_DAY_BUCKETS >= comparison_history_days ())
    return 0;

  for (day = start / COMPARISON_DAY_BUCKETS; day <= (end - 1) / COMPARISON_DAY_BUCKETS; day++)
    if (!activity_day_complete (store, day))
      return 0;

  return 1;
}

/* Extend chart samples into the unfinished period without changing completed totals. */
static void
activity_series (const GComparisonStore *store, const GComparisonInterval *interval,
                 GComparisonWindow *window, int previous) {
  const GComparisonBucket *bucket = NULL;
  GComparisonSeries *series = NULL;
  uint64_t stamp = 0, *total = NULL, *points = NULL;
  uint64_t start = interval->start + (previous ? 0 : interval->length), width = interval->length / interval->points;
  size_t point = 0, count = interval->points + window->live_points;
  int metric = 0;

  for (stamp = start; stamp < start + count * width; stamp++) {
    bucket = &store->buckets[stamp % store->capacity];
    point = (stamp - start) / width;

    for (metric = 0; metric < COMPARISON_ACTIVITY_METRICS; metric++) {
      series = &window->series[metric];
      series->count = count;
      points = previous ? series->previous : series->current;
      total = previous ? &window->previous[metric] : &window->current[metric];
      if (bucket->stamp == stamp) {
        points[point] += bucket->values[metric];
        if (stamp < start + interval->length)
          *total += bucket->values[metric];
      }
    }
  }
}

/* Build completed totals and optionally extend chart samples into the current period.
 *
 * On success, non-zero is returned and totals and series are populated.
 * On missing, partial, or disabled history, zero is returned. */
static int
build_window (const GComparison *snapshot, int index, GComparisonWindow *window, int live) {
  GComparisonInterval interval = { 0 };
  uint64_t end = 0;
  unsigned days = 0, hours = 0;
  int metric = 0;

  memset (window, 0, sizeof (*window));

  if (index <= 0 || index > conf.compare_max_window || !snapshot->anchor)
    return 0;

  days = comparison_windows[index].days;
  hours = comparison_windows[index].hours;
  end = days ? date_ordinal (snapshot->anchor) * COMPARISON_DAY_BUCKETS :
    snapshot->activity->last / COMPARISON_HOUR_BUCKETS * COMPARISON_HOUR_BUCKETS;
  interval.length = days * COMPARISON_DAY_BUCKETS + hours * COMPARISON_HOUR_BUCKETS;
  interval.points = comparison_windows[index].points;

  if (end < 2 * interval.length || ordinal_date (end / COMPARISON_DAY_BUCKETS) != snapshot->anchor)
    return 0;

  interval.start = end - 2 * interval.length;
  format_boundary (window->previous_start, interval.start, !days);
  format_boundary (window->previous_end, end - interval.length - (days ? COMPARISON_DAY_BUCKETS : 0), !days);
  format_boundary (window->current_start, end - interval.length, !days);
  format_boundary (window->current_end, end - (days ? COMPARISON_DAY_BUCKETS : 0), !days);

  if (days && comparison_bucket_date (interval.start) <= snapshot->first)
    return 0;
  if (!activity_available (snapshot, interval.start, end))
    return 0;

  window->completed_points = interval.points;
  window->interval_minutes = interval.length / interval.points * COMPARISON_BUCKET_MINUTES;
  if (live && activity_available (snapshot, interval.start, snapshot->activity->last + 1))
    interval.live_points = (snapshot->activity->last - end) / (interval.length / interval.points) + 1;

  for (metric = 0; metric < COMPARISON_METRICS; metric++)
    if (comparison_metric_enabled (metric))
      window->metrics |= COMPARISON_METRIC_BIT (metric);

  if (!comparison_recent_window (snapshot->recent, &interval, window))
    return 0;

  activity_series (snapshot->activity, &interval, window, 1);
  activity_series (snapshot->activity, &interval, window, 0);
  return 1;
}

/* Build completed-period comparisons for the terminal.
 *
 * On success, non-zero is returned with exact totals and chart samples.
 * On missing or disabled history, zero is returned. */
int
comparison_window (const GComparison *snapshot, int index, GComparisonWindow *window) {
  return build_window (snapshot, index, window, 0);
}

/* Build HTML/JSON comparisons with live samples from the existing retained history.
 *
 * On success, non-zero is returned; totals still exclude the unfinished hour/day.
 * On missing or disabled history, zero is returned. */
int
comparison_live_window (const GComparison *snapshot, int index, GComparisonWindow *window) {
  return build_window (snapshot, index, window, 1);
}
