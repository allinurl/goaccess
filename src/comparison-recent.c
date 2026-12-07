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

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "comparison-recent.h"
#include "error.h"
#include "gkhash.h"
#include "tpl.h"
#include "xmalloc.h"

/* A daily membership mask uses exactly 288 bits (36 bytes), independent of hits. */
#define RECENT_WORD_BITS (sizeof (uint32_t) * CHAR_BIT)
#define RECENT_WORDS ((COMPARISON_DAY_BUCKETS + RECENT_WORD_BITS - 1) / RECENT_WORD_BITS)
/* Most long-tail entries appear in just one hour: encode its twelve bits inline.
 * The high bit instead identifies a full-day bitmap in a contiguous pool. */
#define RECENT_DENSE_FLAG UINT32_C (0x80000000)
#define RECENT_HOUR_MASK ((UINT32_C (1) << COMPARISON_HOUR_BUCKETS) - 1)
/* Small initial pools avoid overallocating for mostly single-hour identities. */
#define RECENT_INITIAL_MASKS 64

typedef struct GRecentBits_ {
  uint32_t words[RECENT_WORDS];
} GRecentBits;

typedef struct GRecentPanel_ {
  khash_t (ii32) *entries;
  GRecentBits *masks;
  uint32_t used, capacity;
  uint64_t hits;
} GRecentPanel;

typedef struct GRecentDay_ {
  uint64_t ordinal;
  GRecentPanel panels[COMPARISON_MEMBERSHIP_METRICS];
} GRecentDay;

struct GComparisonRecent_ {
  uint64_t latest, first;
  size_t capacity;
  GRecentDay *days;
};

/* Keep serialization addresses together for tpl's nested day/module and entry arrays. */
typedef struct GRecentRecord_ {
  uint64_t latest, first, ordinal, hits;
  uint32_t slot, identity;
  GRecentBits bits;
} GRecentRecord;

static const GModule recent_modules[COMPARISON_MEMBERSHIP_METRICS] = {
  REQUESTS, REQUESTS_STATIC, NOT_FOUND, REFERRERS, VISITORS
};

static const GComparisonMetric recent_metrics[COMPARISON_MEMBERSHIP_METRICS] = {
  COMPARISON_URLS, COMPARISON_STATIC_FILES, COMPARISON_NOT_FOUND, COMPARISON_REFERRERS, COMPARISON_VISITORS
};

/* Reuse daily boundaries while scanning identities for one interval. */
typedef struct GRecentRange_ {
  uint64_t base, start;
  unsigned first, last, total_last, width;
  size_t lo, hi;
} GRecentRange;

/* Resolve a tracked panel to its compact slot.
 *
 * On success, the zero-based slot is returned.
 * For an untracked panel, -1 is returned. */
static int
recent_slot (GModule module) {
  switch (module) {
  case VISITORS: return COMPARISON_DISTINCT_METRICS;
  case REQUESTS: return 0;
  case REQUESTS_STATIC: return COMPARISON_STATIC_FILES - COMPARISON_URLS;
  case NOT_FOUND: return COMPARISON_NOT_FOUND - COMPARISON_URLS;
  case REFERRERS: return COMPARISON_REFERRERS - COMPARISON_URLS;
  default: return -1;
  }
}

/* Release a retired date's identity masks, including hash-table capacity. */
static void
recent_clear_day (GRecentDay *day) {
  int slot = 0;

  for (slot = 0; slot < COMPARISON_MEMBERSHIP_METRICS; slot++) {
    kh_destroy (ii32, day->panels[slot].entries);
    free (day->panels[slot].masks);
  }

  memset (day, 0, sizeof (*day));
}

/* Release all recent membership history. */
void
comparison_recent_free (GComparisonRecent *recent) {
  size_t i = 0;

  if (!recent)
    return;

  for (i = 0; i < recent->capacity; i++)
    recent_clear_day (&recent->days[i]);

  free (recent->days);
  free (recent);
}

/* Find a covered date without creating storage.
 *
 * On success, the retained date is returned.
 * For absent or expired history, NULL is returned. */
static const GRecentDay *
recent_find_day (const GComparisonRecent *recent, uint64_t ordinal) {
  const GRecentDay *day = NULL;

  if (!recent || !ordinal || ordinal > recent->latest / COMPARISON_DAY_BUCKETS ||
      recent->latest / COMPARISON_DAY_BUCKETS - ordinal >= recent->capacity)
    return NULL;

  day = &recent->days[ordinal % recent->capacity];
  return day->ordinal == ordinal ? day : NULL;
}

/* Set one five-minute membership bit. */
static void
recent_set_bit (GRecentBits *bits, unsigned bucket) {
  bits->words[bucket / RECENT_WORD_BITS] |= UINT32_C (1) << (bucket % RECENT_WORD_BITS);
}

/* Borrow a full bitmap, expanding an inline hour into caller-owned scratch if needed.
 *
 * On success, the exact daily membership bitmap is returned.
 * The input code must have been created by the membership store. */
static const GRecentBits *
recent_decode (const GRecentPanel *panel, uint32_t code, GRecentBits *scratch) {
  unsigned first = 0, bit = 0;

  if (code & RECENT_DENSE_FLAG)
    return &panel->masks[code & ~RECENT_DENSE_FLAG];

  first = (code >> COMPARISON_HOUR_BUCKETS) * COMPARISON_HOUR_BUCKETS;
  code &= RECENT_HOUR_MASK;
  memset (scratch, 0, sizeof (*scratch));

  for (bit = 0; bit < COMPARISON_HOUR_BUCKETS; bit++)
    if (code & (UINT32_C (1) << bit))
      recent_set_bit (scratch, first + bit);

  return scratch;
}

/* Append a multi-hour bitmap to the panel's contiguous pool.
 *
 * On success, its tagged pool index is returned.
 * On allocation failure or index exhaustion, the process terminates. */
static uint32_t
recent_dense_code (GRecentPanel *panel, const GRecentBits *bits) {
  uint32_t capacity = 0;

  if (panel->used == panel->capacity) {
    capacity = panel->capacity ? panel->capacity * 2 : RECENT_INITIAL_MASKS;
    if (capacity <= panel->capacity || capacity >= RECENT_DENSE_FLAG ||
        SIZE_MAX / capacity < sizeof (*panel->masks))
      FATAL ("Recent distinct bitmap capacity exceeded.");

    panel->masks = xrealloc (panel->masks, (size_t) capacity * sizeof (*panel->masks));
    panel->capacity = capacity;
  }

  panel->masks[panel->used] = *bits;
  return RECENT_DENSE_FLAG | panel->used++;
}

/* Encode a restored bitmap inline when all memberships lie in one hour.
 *
 * On success, the inline hour or tagged bitmap index is returned.
 * On allocation failure, the process terminates. */
static uint32_t
recent_encode (GRecentPanel *panel, const GRecentBits *bits) {
  unsigned bucket = 0, hour = 0;
  uint32_t code = 0;

  for (bucket = 0; bucket < COMPARISON_DAY_BUCKETS; bucket++) {
    if (!(bits->words[bucket / RECENT_WORD_BITS] & (UINT32_C (1) << (bucket % RECENT_WORD_BITS))))
      continue;

    hour = bucket / COMPARISON_HOUR_BUCKETS;
    if (code && (code >> COMPARISON_HOUR_BUCKETS) != hour)
      return recent_dense_code (panel, bits);

    code |= hour << COMPARISON_HOUR_BUCKETS;
    code |= UINT32_C (1) << (bucket % COMPARISON_HOUR_BUCKETS);
  }

  return code;
}

/* Add a bucket to an inline hour or promote it once to a full daily bitmap. */
static void
recent_add_bucket (GRecentPanel *panel, uint32_t *code, unsigned bucket) {
  GRecentBits bits = { 0 };
  unsigned hour = bucket / COMPARISON_HOUR_BUCKETS;

  if (*code & RECENT_DENSE_FLAG) {
    recent_set_bit (&panel->masks[*code & ~RECENT_DENSE_FLAG], bucket);
    return;
  }
  if (!*code || (*code >> COMPARISON_HOUR_BUCKETS) == hour) {
    *code |= hour << COMPARISON_HOUR_BUCKETS;
    *code |= UINT32_C (1) << (bucket % COMPARISON_HOUR_BUCKETS);
    return;
  }

  recent_decode (panel, *code, &bits);
  recent_set_bit (&bits, bucket);
  *code = recent_dense_code (panel, &bits);
}

/* Trim expired hours and rebuild compact tables so deleted identities release RAM. */
static void
recent_trim_day (GRecentDay *day, unsigned first) {
  GRecentPanel compact = { 0 }, *panel = NULL;
  GRecentBits scratch = { 0 }, bits = { 0 };
  khint_t k = 0, dest = 0;
  unsigned word = 0;
  uint32_t any = 0;
  int slot = 0, ret = 0;

  for (slot = 0; slot < COMPARISON_MEMBERSHIP_METRICS; slot++) {
    panel = &day->panels[slot];
    if (!panel->entries)
      continue;

    memset (&compact, 0, sizeof (compact));
    compact.hits = panel->hits;

    for (k = kh_begin (panel->entries); k != kh_end (panel->entries); k++) {
      if (!kh_exist (panel->entries, k))
        continue;

      bits = *recent_decode (panel, kh_val (panel->entries, k), &scratch);
      any = 0;

      for (word = 0; word < RECENT_WORDS; word++) {
        if (word < first / RECENT_WORD_BITS)
          bits.words[word] = 0;
        else if (word == first / RECENT_WORD_BITS)
          bits.words[word] &= UINT32_MAX << (first % RECENT_WORD_BITS);

        any |= bits.words[word];
      }

      if (!any)
        continue;

      if (!compact.entries && !(compact.entries = kh_init (ii32)))
        FATAL ("Unable to allocate recent distinct history.");

      dest = kh_put (ii32, compact.entries, kh_key (panel->entries, k), &ret);
      if (ret < 0)
        FATAL ("Unable to compact recent distinct history.");

      kh_val (compact.entries, dest) = recent_encode (&compact, &bits);
    }

    kh_destroy (ii32, panel->entries);
    free (panel->masks);
    *panel = compact;
  }
}

/* Advance the configured history horizon once per request, before panel mapping. */
void
comparison_recent_advance (uint64_t stamp) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  GComparisonRecent *recent = db->comparison_recent;
  GRecentDay *day = NULL;
  uint64_t ordinal = stamp / COMPARISON_DAY_BUCKETS, first = 0, previous = 0;
  size_t i = 0;

  if (!conf.compare_max_window)
    return;

  if (!recent) {
    recent = db->comparison_recent = xcalloc (1, sizeof (*recent));
    recent->capacity = comparison_history_days ();
    recent->days = xcalloc (recent->capacity, sizeof (*recent->days));
  }

  previous = recent->first;

  if (stamp > recent->latest)
    recent->latest = stamp;

  first = comparison_history_start (recent->latest);
  if (first < previous)
    first = previous;

  recent->first = first;

  if (first != previous) {
    for (i = 0; i < recent->capacity; i++) {
      day = &recent->days[i];
      if (!day->ordinal)
        continue;

      if ((day->ordinal + 1) * COMPARISON_DAY_BUCKETS <= first)
        recent_clear_day (day);
      else if (day->ordinal * COMPARISON_DAY_BUCKETS < first)
        recent_trim_day (day, first % COMPARISON_DAY_BUCKETS);
    }
  }
  if ((ordinal + 1) * COMPARISON_DAY_BUCKETS <= first)
    return;

  recent->days[ordinal % recent->capacity].ordinal = ordinal;
}

/* Record an existing panel identity in its five-minute membership mask. */
void
comparison_recent_record (GModule module, uint32_t identity, uint64_t stamp) {
  GKDB *db = NULL;
  GComparisonRecent *recent = NULL;
  GRecentDay *day = NULL;
  GRecentPanel *panel = NULL;

  khash_t (ii32) *entries = NULL;
  uint64_t ordinal = stamp / COMPARISON_DAY_BUCKETS;
  unsigned bucket = stamp % COMPARISON_DAY_BUCKETS;
  int slot = recent_slot (module), ret = 0;
  khint_t k = 0;

  if (slot < 0 || !stamp)
    return;

  db = get_db_instance (DB_INSTANCE);
  recent = db->comparison_recent;
  if (!recent_find_day (recent, ordinal))
    return;

  day = &recent->days[ordinal % recent->capacity];
  panel = &day->panels[slot];
  panel->hits++;

  if (stamp < recent->first || (module == VISITORS && !identity))
    return;

  if (!(entries = panel->entries))
    entries = panel->entries = kh_init (ii32);
  if (!entries)
    FATAL ("Unable to allocate recent distinct history.");

  k = kh_put (ii32, entries, identity, &ret);
  if (ret < 0)
    FATAL ("Unable to grow recent distinct history.");
  if (ret)
    kh_val (entries, k) = 0;

  recent_add_bucket (panel, &kh_val (entries, k), bucket);
}

/* Discard recent identities when their source date is removed by retention. */
void
comparison_recent_remove (uint32_t date) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  GComparisonRecent *recent = db->comparison_recent;
  size_t i = 0;

  if (!recent)
    return;

  for (i = 0; i < recent->capacity; i++)
    if (comparison_bucket_date (recent->days[i].ordinal * COMPARISON_DAY_BUCKETS) == date)
      recent_clear_day (&recent->days[i]);
}

/* Verify membership coverage against the authoritative retained panel hit counts.
 *
 * On complete coverage, non-zero is returned.
 * On missing times, legacy restores, or discarded history, zero is returned. */
static int
recent_complete (const GComparisonRecent *recent, const GComparisonInterval *interval, int slot) {
  const GRecentDay *day = NULL;

  khash_t (su64) *metadata = NULL;
  uint64_t ordinal = 0, end = interval->start + 2 * interval->length +
    interval->live_points * (interval->length / interval->points);
  uint32_t date = 0;

  for (ordinal = interval->start / COMPARISON_DAY_BUCKETS; ordinal <= (end - 1) / COMPARISON_DAY_BUCKETS; ordinal++) {
    if (!(day = recent_find_day (recent, ordinal)))
      return 0;

    date = comparison_bucket_date (ordinal * COMPARISON_DAY_BUCKETS);
    metadata = get_hash (recent_modules[slot], date, MTRC_METADATA);
    if (!metadata || get_su64 (metadata, "hits") != day->panels[slot].hits)
      return 0;
  }

  return 1;
}

/* Test whether an identity occurred within a half-open daily bucket range.
 *
 * On a matching membership bit, non-zero is returned.
 * For an empty intersection, zero is returned. */
static int
recent_intersects (const GRecentBits *bits, unsigned first, unsigned end) {
  unsigned word = first / RECENT_WORD_BITS, last = (end - 1) / RECENT_WORD_BITS;
  uint32_t mask = UINT32_MAX << (first % RECENT_WORD_BITS);

  for (; word <= last; word++) {
    if (word == last)
      mask &= UINT32_MAX >> (RECENT_WORD_BITS - 1 - (end - 1) % RECENT_WORD_BITS);
    if (bits->words[word] & mask)
      return 1;

    mask = UINT32_MAX;
  }

  return 0;
}

/* Prepare daily limits for chart samples that never cross a calendar boundary. */
static void
recent_range (const GComparisonInterval *interval, uint64_t ordinal, GRecentRange *range) {
  uint64_t total_end = interval->start + interval->length,
    end = total_end + interval->live_points * (interval->length / interval->points);

  range->base = ordinal * COMPARISON_DAY_BUCKETS;
  range->start = interval->start;
  range->width = interval->length / interval->points;
  range->first = interval->start > range->base ? interval->start - range->base : 0;
  range->last = end < range->base + COMPARISON_DAY_BUCKETS ? end - range->base : COMPARISON_DAY_BUCKETS;
  range->total_last = total_end <= range->base ? 0 :
    total_end < range->base + COMPARISON_DAY_BUCKETS ? total_end - range->base : COMPARISON_DAY_BUCKETS;
  range->lo = (range->base + range->first - range->start) / range->width;
  range->hi = (range->base + range->last - range->start) / range->width;
}

/* Add one identity to every chart sample, including the unfinished period.
 *
 * With membership in the completed period, non-zero is returned.
 * With membership only in live samples or no membership, zero is returned. */
static int
recent_sample_entry (const GRecentPanel *panel, uint32_t code, const GRecentRange *range, uint64_t *points) {
  GRecentBits scratch = { 0 };
  const GRecentBits *bits = NULL;
  size_t point = 0, lo = range->lo, hi = range->hi;
  unsigned hour_start = 0, hour_end = 0, bucket = 0;

  if (!(code & RECENT_DENSE_FLAG)) {
    hour_start = (code >> COMPARISON_HOUR_BUCKETS) * COMPARISON_HOUR_BUCKETS;
    hour_end = hour_start + COMPARISON_HOUR_BUCKETS;
    if (hour_end <= range->first || hour_start >= range->last)
      return 0;

    if (hour_start > range->first)
      lo = (range->base + hour_start - range->start) / range->width;
    if (hour_end < range->last)
      hi = (range->base + hour_end - 1 - range->start) / range->width + 1;
  }

  bits = recent_decode (panel, code, &scratch);
  if (!recent_intersects (bits, range->first, range->last))
    return 0;

  for (point = lo; point < hi; point++) {
    bucket = range->start + point * range->width - range->base;
    if (recent_intersects (bits, bucket, bucket + range->width))
      points[point]++;
  }

  return range->first < range->total_last && recent_intersects (bits, range->first, range->total_last);
}

/* Count one panel interval with a scratch bitset shared across dates.
 *
 * On success, the exact cardinality is returned and chart samples are filled.
 * For an empty interval, zero is returned. */
static uint64_t
recent_count (const GComparisonRecent *recent, const GComparisonInterval *interval, int slot,
              GDistinctSet *seen, uint64_t *points) {
  const GRecentDay *day = NULL;
  const GRecentPanel *panel = NULL;
  GRecentRange range = { 0 };
  uint64_t ordinal = 0, end = interval->start + interval->length +
    interval->live_points * (interval->length / interval->points);
  uint32_t key = 0;
  khint_t k = 0;

  for (ordinal = interval->start / COMPARISON_DAY_BUCKETS; ordinal <= (end - 1) / COMPARISON_DAY_BUCKETS; ordinal++) {
    day = recent_find_day (recent, ordinal);
    panel = &day->panels[slot];
    if (!panel->entries)
      continue;

    recent_range (interval, ordinal, &range);

    for (k = kh_begin (panel->entries); k != kh_end (panel->entries); k++) {
      if (!kh_exist (panel->entries, k))
        continue;

      key = ht_get_cache_key (recent_modules[slot], kh_key (panel->entries, k));
      if (key && recent_sample_entry (panel, kh_val (panel->entries, k), &range, points))
        ht_distinct_insert (seen, key);
    }
  }

  return seen->count;
}

/* Reuse existing IP/user-agent fingerprints to deduplicate visitors across dates.
 *
 * On success, the exact cardinality is returned and chart samples are filled.
 * For an interval with no eligible visitors, zero is returned. */
static uint64_t
recent_count_visitors (const GComparisonRecent *recent, const GComparisonInterval *interval,
                       khash_t (u648) *seen, uint64_t *points) {
  const GRecentDay *day = NULL;
  const GRecentPanel *panel = NULL;
  GRecentRange range = { 0 };

  khash_t (u6432) *identities = NULL;
  khint_t k = 0, entry = 0;
  uint64_t ordinal = 0, end = interval->start + interval->length +
    interval->live_points * (interval->length / interval->points);
  uint32_t key = 0;
  int ret = 0;

  kh_clear (u648, seen);

  for (ordinal = interval->start / COMPARISON_DAY_BUCKETS; ordinal <= (end - 1) / COMPARISON_DAY_BUCKETS; ordinal++) {
    day = recent_find_day (recent, ordinal);
    panel = &day->panels[COMPARISON_DISTINCT_METRICS];
    if (!panel->entries || !kh_size (panel->entries))
      continue;

    identities = get_hash (-1, comparison_bucket_date (ordinal * COMPARISON_DAY_BUCKETS), MTRC_UNIQUE_KEYS);
    recent_range (interval, ordinal, &range);

    for (k = kh_begin (identities); k != kh_end (identities); k++) {
      if (!kh_exist (identities, k))
        continue;

      key = kh_val (identities, k) & ~VISITOR_COUNTED_BIT;
      entry = kh_get (ii32, panel->entries, key);
      if (entry == kh_end (panel->entries) ||
          !recent_sample_entry (panel, kh_val (panel->entries, entry), &range, points))
        continue;

      kh_put (u648, seen, kh_key (identities, k), &ret);
      if (ret < 0)
        FATAL ("Unable to count distinct visitors.");
    }
  }

  return kh_size (seen);
}

/* Populate exact totals and samples only when every enabled panel has complete history.
 *
 * On success, non-zero is returned.
 * With missing history for any enabled metric, zero is returned. */
int
comparison_recent_window (const GComparisonRecent *recent, const GComparisonInterval *interval,
                          GComparisonWindow *window) {
  GComparisonInterval selected = *interval, completed = *interval;
  GDistinctSet seen = { 0 };
  GComparisonSeries *series = NULL;

  khash_t (u648) *visitors = NULL;
  size_t largest = 0, bytes = 0;
  int slot = 0, metric = 0;

  if (!recent || interval->start < recent->first)
    return 0;

  completed.live_points = 0;
  for (slot = 0; slot < COMPARISON_MEMBERSHIP_METRICS; slot++) {
    metric = recent_metrics[slot];
    if (!comparison_metric_enabled (metric))
      continue;
    if (!recent_complete (recent, &completed, slot))
      return 0;
    /* Legacy restores may cover completed dates without the current date. */
    if (selected.live_points && !recent_complete (recent, &selected, slot))
      selected.live_points = 0;

    bytes = metric == COMPARISON_VISITORS ? 0 : ht_distinct_bytes (recent_modules[slot]);
    if (bytes > largest)
      largest = bytes;
  }

  if (largest)
    seen.bits = xmalloc (largest);

  window->live_points = selected.live_points;
  for (slot = 0; slot < COMPARISON_MEMBERSHIP_METRICS; slot++) {
    metric = recent_metrics[slot];
    if (!comparison_metric_enabled (metric))
      continue;

    series = &window->series[metric];
    series->count = selected.points + selected.live_points;
    selected.start = interval->start;

    if (metric == COMPARISON_VISITORS) {
      if (!(visitors = kh_init (u648)))
        FATAL ("Unable to allocate the visitor comparison set.");

      window->previous[metric] = recent_count_visitors (recent, &selected, visitors, series->previous);
      selected.start += interval->length;
      window->current[metric] = recent_count_visitors (recent, &selected, visitors, series->current);
      kh_destroy (u648, visitors);
      continue;
    }

    bytes = ht_distinct_bytes (recent_modules[slot]);
    if (!bytes)
      continue;

    memset (seen.bits, 0, bytes);
    seen.count = 0;
    window->previous[metric] = recent_count (recent, &selected, slot, &seen, series->previous);
    memset (seen.bits, 0, bytes);
    seen.count = 0;
    selected.start += interval->length;
    window->current[metric] = recent_count (recent, &selected, slot, &seen, series->current);
  }

  free (seen.bits);
  return 1;
}

/* Map the stable numeric identity format without serializing cache IDs or strings.
 *
 * On success, a tpl serialization node is returned.
 * On allocation failure, NULL is returned. */
static tpl_node *
recent_map_record (GRecentRecord *record) {
  char format[] = "UUA(UuUA(uu#))";

  return tpl_map (format, &record->latest, &record->first, &record->ordinal, &record->slot, &record->hits,
                  &record->identity, record->bits.words, (int) RECENT_WORDS);
}

/* Pack recent membership masks for the existing atomic database writer.
 *
 * On success, the caller-owned serialization node is returned.
 * On serialization allocation failure, NULL is returned. */
tpl_node *
comparison_recent_pack (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  const GComparisonRecent *recent = db->comparison_recent;
  const GRecentDay *day = NULL;
  GRecentRecord record = { 0 };
  GRecentBits scratch = { 0 };

  khash_t (ii32) *entries = NULL;
  tpl_node *tn = recent_map_record (&record);
  khint_t k = 0;
  size_t i = 0;

  if (!tn)
    return NULL;

  record.latest = recent ? recent->latest : 0;
  record.first = recent ? recent->first : 0;

  for (i = 0; recent && i < recent->capacity; i++) {
    day = &recent->days[i];
    if (!(record.ordinal = day->ordinal))
      continue;

    for (record.slot = 0; record.slot < COMPARISON_MEMBERSHIP_METRICS; record.slot++) {
      entries = day->panels[record.slot].entries;
      record.hits = day->panels[record.slot].hits;

      for (k = 0; entries && k != kh_end (entries); k++) {
        if (!kh_exist (entries, k))
          continue;

        record.identity = kh_key (entries, k);
        record.bits = *recent_decode (&day->panels[record.slot], kh_val (entries, k), &scratch);
        tpl_pack (tn, 2);
      }

      tpl_pack (tn, 1);
    }
  }

  tpl_pack (tn, 0);
  return tn;
}

/* Restore one date/module array, rejecting duplicate identities and empty masks.
 *
 * On success, non-zero is returned.
 * On malformed data, zero is returned. */
static int
recent_restore_entries (tpl_node *tn, GRecentRecord *record, GRecentDay *day) {
  GRecentPanel *panel = &day->panels[record->slot];

  khash_t (ii32) *entries = NULL;
  khint_t k = 0;
  int ret = 0;
  size_t word = 0;
  uint32_t any = 0;

  entries = panel->entries = kh_init (ii32);
  if (!entries)
    return 0;

  while (tpl_unpack (tn, 2) > 0) {
    any = 0;
    for (word = 0; word < RECENT_WORDS; word++)
      any |= record->bits.words[word];

    if (!any)
      return 0;

    k = kh_put (ii32, entries, record->identity, &ret);
    if (ret <= 0)
      return 0;

    kh_val (entries, k) = recent_encode (panel, &record->bits);
  }

  return kh_size (entries) <= record->hits;
}

/* Restore bounded recent history independently of cache ID ordering.
 *
 * On success, non-zero is returned.
 * On malformed or unreadable history, zero is returned and partial data is freed. */
int
comparison_recent_restore (const char *path) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  GComparisonRecent *recent = xcalloc (1, sizeof (*recent));
  GRecentDay *day = NULL;
  GRecentRecord record = { 0 };
  tpl_node *tn = recent_map_record (&record);
  int valid = 0;
  size_t i = 0;

  if (!tn || tpl_load (tn, TPL_FILE, path) != 0 || tpl_unpack (tn, 0) <= 0)
    goto cleanup;
  if ((record.latest && !comparison_bucket_date (record.latest)) || record.first > record.latest ||
      record.first % COMPARISON_HOUR_BUCKETS)
    goto cleanup;

  recent->latest = record.latest;
  recent->first = comparison_history_start (recent->latest);
  if (recent->first < record.first)
    recent->first = record.first;

  recent->capacity = comparison_history_days ();
  recent->days = xcalloc (recent->capacity, sizeof (*recent->days));

  while (tpl_unpack (tn, 1) > 0) {
    if (!record.ordinal || record.ordinal > recent->latest / COMPARISON_DAY_BUCKETS ||
        recent->latest / COMPARISON_DAY_BUCKETS - record.ordinal >= COMPARISON_MAX_HISTORY_DAYS || record.slot >= COMPARISON_MEMBERSHIP_METRICS)
      goto cleanup;

    if ((record.ordinal + 1) * COMPARISON_DAY_BUCKETS <= recent->first)
      continue;

    day = &recent->days[record.ordinal % recent->capacity];
    if (day->panels[record.slot].entries)
      goto cleanup;

    day->ordinal = record.ordinal;
    day->panels[record.slot].hits = record.hits;
    if (!recent_restore_entries (tn, &record, day))
      goto cleanup;
  }

  for (i = 0; i < recent->capacity; i++) {
    day = &recent->days[i];
    if (day->ordinal && day->ordinal * COMPARISON_DAY_BUCKETS < recent->first)
      recent_trim_day (day, recent->first % COMPARISON_DAY_BUCKETS);
  }

  comparison_recent_free (db->comparison_recent);
  db->comparison_recent = recent;
  valid = 1;

cleanup:
  if (tn)
    tpl_free (tn);
  if (!valid)
    comparison_recent_free (recent);

  return valid;
}
