/**
 * overall.c -- terminal overview and comparison tables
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

#if HAVE_CONFIG_H
#include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "ui.h"
#include "color.h"
#include "comparison.h"
#include "error.h"
#include "gkhash.h"
#include "goaccess.h"
#include "util.h"
#include "xmalloc.h"

/* Each group has up to five metrics, including the optional live request rate. */
#define OVERVIEW_GROUP_ROWS 5
/* Leave a gutter between groups, cells between columns, and a safe right edge. */
#define OVERVIEW_MARGIN 2
#define OVERVIEW_GUTTER 3
#define OVERVIEW_CELL_GAP 2
#define OVERVIEW_RIGHT_MARGIN 1
/* Prefer six dashboard rows, but leave at least one on very small terminals. */
#define OVERVIEW_PANEL_ROWS 6
#define OVERVIEW_MAIN_GAP 1
/* A condensed overview leaves space for the dashboard on short terminals. */
#define OVERVIEW_TINY_ROWS 5

typedef enum OverviewGroup_ {
  OVERVIEW_TRAFFIC_GROUP,
  OVERVIEW_CONTENT_GROUP,
  OVERVIEW_LOG_GROUP,
  OVERVIEW_GROUPS
} OverviewGroup;

/* Report and window values share a row; unavailable comparisons use a dash. */
typedef enum OverviewColumn_ {
  OVERVIEW_METRIC_LABEL,
  OVERVIEW_REPORT,
  OVERVIEW_WINDOW,
  OVERVIEW_CHANGE,
  OVERVIEW_COLUMNS
} OverviewColumn;

typedef struct OverviewRow_ {
  const char *label;
  GComparisonMetric metric;
  uint64_t total;
  char *text[OVERVIEW_COLUMNS];
  GColorItem change_color;
  int comparable;
} OverviewRow;

typedef struct OverviewTable_ {
  const char *label;
  OverviewRow rows[OVERVIEW_GROUP_ROWS];
  size_t count;
  int widths[OVERVIEW_COLUMNS], width, x, y, comparison;
} OverviewTable;

typedef struct Overview_ {
  GComparison snapshot;
  GComparisonWindow window;
  OverviewTable tables[OVERVIEW_GROUPS];
  char *period, *heading, *source, *log_summary;
  int available, report, compare, side_by_side, log_column, spacious, tiny;
  int controls_y, period_y, footer_y, footer_rows, height;
} Overview;

/* Render text inside its assigned cells without splitting UTF-8 characters. */
static void
overview_text (WINDOW *win, const char *text, int y, int x, int width, GColorItem item) {
  GColors *color = get_color (item);
  int available = MIN (width, getmaxx (win) - x - OVERVIEW_RIGHT_MARGIN);

  if (!text || y < 0 || y >= getmaxy (win) || x < 0 || available <= 0)
    return;

  wattron (win, color->attr | COLOR_PAIR (color->pair->idx));
  mvwaddnstr (win, y, x, text, str_cell_prefix (text, available));
  wattroff (win, color->attr | COLOR_PAIR (color->pair->idx));
}

/* Right-align a value within its measured column. */
static void
overview_value (WINDOW *win, const char *text, int y, int x, int width, GColorItem color) {
  int padding = MAX (width - (int) str_cell_width (text), 0);

  overview_text (win, text, y, x + padding, width - padding, color);
}

/* Check whether the build and current locale support UTF-8 arrows.
 *
 * On success, non-zero is returned.
 * For narrow curses or a non-UTF-8 locale, zero is returned. */
static int
overview_utf8 (void) {
#ifdef HAVE_LIBNCURSESW
  mbstate_t state = { 0 };
  wchar_t ch = 0;
  const char *arrow = "↑";

  return mbrtowc (&ch, arrow, strlen (arrow), &state) == strlen (arrow) && ch == L'\u2191';
#else
  return 0;
#endif
}

/* Format a directional change without inventing a percentage for a zero baseline.
 *
 * On success, an allocated change string is returned.
 * On allocation failure, the process terminates. */
static char *
overview_change (uint64_t current, uint64_t previous) {
  int utf8 = overview_utf8 ();
  const char *direction = current > previous ? (utf8 ? "↑" : "^") :
    current < previous ? (utf8 ? "↓" : "v") : (utf8 ? "→" : "=");
  char *text = NULL;
  long double percent = 0.0L;
  size_t length = 0;

  if (!previous && current)
    return xstrdup (_(COMPARE_TUI_NO_BASELINE));
  if (current == previous)
    return xstrdup (utf8 ? "→ 0.0%" : "= 0.0%");

  percent = current > previous ? (long double) current - previous : (long double) previous - current;
  percent = percent / previous * 100.0L;
  if (percent < 0.1L) {
    length = snprintf (NULL, 0, "%s <0.1%%", direction) + 1;
    text = xmalloc (length);
    snprintf (text, length, "%s <0.1%%", direction);
    return text;
  }

  length = snprintf (NULL, 0, "%s %.1Lf%%", direction, percent) + 1;
  text = xmalloc (length);
  snprintf (text, length, "%s %.1Lf%%", direction, percent);
  return text;
}

/* Choose semantic colors only for metrics with a defined preferred direction.
 *
 * On a directional change with a baseline, a positive, negative, or neutral color is returned.
 * Without a baseline or a change, the muted color is returned. */
static GColorItem
overview_change_color (GComparisonMetric metric, uint64_t current, uint64_t previous) {
  /* More traffic/visitors/referrers and fewer errors/broken URLs use the preferred color. */
  static const int preference[COMPARISON_METRICS] = {
    [COMPARISON_REQUESTS] = 1,
    [COMPARISON_VISITORS] = 1,
    [COMPARISON_REFERRERS] = 1,
    [COMPARISON_ERRORS] = -1,
    [COMPARISON_NOT_FOUND] = -1,
  };
  int direction = current > previous ? 1 : -1;

  if (!previous || current == previous)
    return COLOR_PANEL_DESC;
  if (!preference[metric])
    return COLOR_OVERALL_LBLS;

  return direction == preference[metric] ? COLOR_COMPARISON_POSITIVE : COLOR_COMPARISON_NEGATIVE;
}

/* Read the existing report total for a metric without allocating new history.
 *
 * On success, the report total is returned.
 * For an unknown metric, zero is returned. */
static uint64_t
overview_total (GComparisonMetric metric) {
  switch (metric) {
  case COMPARISON_REQUESTS: return ht_sum_valid ();
  case COMPARISON_VISITORS: return ht_sum_uniq_visitors ();
  case COMPARISON_BANDWIDTH: return ht_sum_bw ();
  case COMPARISON_STATIC:
  case COMPARISON_ANALYZED:
  case COMPARISON_ERRORS: return comparison_total (metric);
  case COMPARISON_URLS: return ht_get_size_datamap (REQUESTS);
  case COMPARISON_STATIC_FILES: return ht_get_size_datamap (REQUESTS_STATIC);
  case COMPARISON_NOT_FOUND: return ht_get_size_datamap (NOT_FOUND);
  case COMPARISON_REFERRERS: return ht_get_size_datamap (REFERRERS);
  case COMPARISON_METRICS: return ht_get_invalid ();
  }

  return 0;
}

/* Format bandwidth or a grouped request/entry count.
 *
 * On success, an allocated value string is returned.
 * On allocation failure, the process terminates. */
static char *
overview_metric_value (GComparisonMetric metric, uint64_t value) {
  return metric == COMPARISON_BANDWIDTH ? filesize_str (value) : u64_to_grouped_str (value);
}

/* Add one enabled metric, with report values and explicitly unavailable comparisons. */
static void
overview_add_row (Overview *view, OverviewTable *table, GComparisonMetric metric, const char *label) {
  OverviewRow *row = NULL;

  if (metric != COMPARISON_METRICS && !comparison_metric_enabled (metric))
    return;

  row = &table->rows[table->count++];
  row->label = label;
  row->metric = metric;
  row->total = overview_total (metric);
  row->text[OVERVIEW_REPORT] = overview_metric_value (metric, row->total);
  row->comparable = metric != COMPARISON_METRICS && view->available &&
    (view->window.metrics & COMPARISON_METRIC_BIT (metric));
  row->change_color = COLOR_PANEL_DESC;
  if (!row->comparable) {
    row->text[OVERVIEW_WINDOW] = xstrdup ("-");
    row->text[OVERVIEW_CHANGE] = xstrdup ("-");
    return;
  }

  row->text[OVERVIEW_WINDOW] = overview_metric_value (metric, view->window.current[metric]);
  row->text[OVERVIEW_CHANGE] = overview_change (view->window.current[metric], view->window.previous[metric]);
  row->change_color = overview_change_color (metric, view->window.current[metric], view->window.previous[metric]);
}

/* Populate stable metric groups so window changes never reorder their rows. */
static void
overview_tables (Overview *view) {
  OverviewTable *traffic = &view->tables[OVERVIEW_TRAFFIC_GROUP], *content = &view->tables[OVERVIEW_CONTENT_GROUP];

  traffic->label = _(OVERVIEW_TRAFFIC);
  content->label = _(OVERVIEW_CONTENT);
  traffic->comparison = content->comparison = 1;
  overview_add_row (view, traffic, COMPARISON_REQUESTS, T_VALID);
  overview_add_row (view, traffic, COMPARISON_VISITORS, T_UNIQUE_VISITORS);
  overview_add_row (view, traffic, COMPARISON_BANDWIDTH, _(OVERVIEW_BANDWIDTH));
  overview_add_row (view, traffic, COMPARISON_STATIC, T_STATIC_REQUESTS);
  overview_add_row (view, traffic, COMPARISON_REFERRERS, T_REFERRER);
  overview_add_row (view, content, COMPARISON_URLS, T_UNIQUE_FILES);
  overview_add_row (view, content, COMPARISON_STATIC_FILES, T_STATIC_FILES);
  overview_add_row (view, content, COMPARISON_ERRORS, T_HTTP_ERRORS);
  overview_add_row (view, content, COMPARISON_NOT_FOUND, T_UNIQUE404);
  overview_add_row (view, content, COMPARISON_METRICS, T_FAILED);
}

/* Format a log boundary using its recorded calendar fields, without timezone conversion.
 *
 * On success, an allocated label is returned.
 * If the boundary cannot be formatted, its original text is returned as an allocated copy. */
static char *
overview_date (const char *date, const char *format) {
  char *label = get_visitors_date (date, strchr (date, ' ') ? "%Y-%m-%d %H:%M" : "%Y-%m-%d", format);

  return label ? label : xstrdup (date);
}

/* Format an hourly or daily period, shortening repeated calendar fields.
 *
 * On success, an allocated period label is returned.
 * On allocation failure, the process terminates. */
static char *
overview_period (const char *start, const char *end) {
  char *first = NULL, *last = NULL, *label = NULL;
  int hourly = strchr (start, ' ') != NULL;
  size_t length = 0;

  if (!strcmp (start, end))
    return overview_date (start, "%a %d %b");

  first = overview_date (start, hourly ? "%d %b %H:%M" : "%d %b");
  last = overview_date (end, hourly && !strncmp (start, end, strcspn (start, " ")) ? "%H:%M" :
                        hourly ? "%d %b %H:%M" : "%d %b");
  length = snprintf (NULL, 0, "%s - %s", first, last) + 1;
  label = xmalloc (length);
  snprintf (label, length, "%s - %s", first, last);
  free (first);
  free (last);
  return label;
}

/* Prepare the selected and baseline periods above the fixed table headings. */
static void
overview_period_labels (Overview *view) {
  char *current = NULL, *previous = NULL;
  size_t length = 0;

  if (!conf.compare_window) {
    view->period = xstrdup (conf.compare_max_window ? _(OVERVIEW_OFF_NOTE) : _(OVERVIEW_DISABLED_NOTE));
    return;
  }
  if (!view->available) {
    view->period = xstrdup (_(OVERVIEW_HISTORY_NOTE));
    return;
  }

  current = overview_period (view->window.current_start, view->window.current_end);
  previous = overview_period (view->window.previous_start, view->window.previous_end);
  length = snprintf (NULL, 0, "%s  %s  %s", current, _(COMPARE_VS), previous) + 1;
  view->period = xmalloc (length);
  snprintf (view->period, length, "%s  %s  %s", current, _(COMPARE_VS), previous);
  free (current);
  free (previous);
}

/* Prepare the full-report date range and log source for the overview bar. */
static void
overview_heading (Overview *view, GHolder *holder) {
  char *first = NULL, *last = NULL;
  size_t length = 0;

  view->source = get_log_source_str (0);
  if (!holder->idx || get_start_end_parsing_dates (&first, &last, "%d/%b/%Y")) {
    view->heading = xstrdup (T_DASH_HEAD);
    return;
  }

  length = snprintf (NULL, 0, "%s (%s - %s)", T_DASH_HEAD, first, last) + 1;
  view->heading = xmalloc (length);
  snprintf (view->heading, length, "%s (%s - %s)", T_DASH_HEAD, first, last);
  free (first);
  free (last);
}

/* Add a report-only diagnostic, taking ownership of its formatted value. */
static void
overview_add_log_row (OverviewTable *table, const char *label, uint64_t total, char *value) {
  OverviewRow *row = &table->rows[table->count++];

  row->label = label;
  row->metric = COMPARISON_METRICS;
  row->total = total;
  row->text[OVERVIEW_REPORT] = value;
}

/* Collect log diagnostics once for either the third table or the compact footer. */
static void
overview_log (Overview *view, const GRealtimeStats *realtime) {
  OverviewTable *table = &view->tables[OVERVIEW_LOG_GROUP];
  uint64_t total = ht_get_processed ();

  table->label = _(OVERVIEW_LOG);
  overview_add_log_row (table, T_REQUESTS, total, u64_to_grouped_str (total));
  if (realtime && realtime->enabled) {
    total = realtime->request_rate;
    overview_add_log_row (table, T_REQ_PER_SEC, total, u64_to_scaled_str (total, REQUEST_RATE_SCALE));
  }

  total = ht_get_excluded_ips ();
  overview_add_log_row (table, T_EXCLUDE_IP, total, u64_to_grouped_str (total));
#ifdef HAVE_LIBMAXMINDDB
  total = ht_get_excluded_asns ();
  overview_add_log_row (table, T_EXCLUDE_ASN, total, u64_to_grouped_str (total));
#endif
  total = get_log_sizes ();
  overview_add_log_row (table, T_LOG, total, filesize_str (total));
}

/* Format parsing duration and average throughput for the Log heading or compact footer. */
static void
overview_log_summary (Overview *view, const GRealtimeStats *realtime) {
  uint32_t seconds = ht_get_processing_time ();
  char *rate = realtime && seconds ? u64_to_grouped_str (realtime->parsing_rate) : xstrdup ("-");
  size_t length = snprintf (NULL, 0, "%s %us - %s/s", _(OVERVIEW_PARSING_TIME), seconds, rate) + 1;

  view->log_summary = xmalloc (length);
  snprintf (view->log_summary, length, "%s %us - %s/s", _(OVERVIEW_PARSING_TIME), seconds, rate);
  free (rate);
}

/* Measure each column once per redraw, including translated headings. */
static void
overview_measure (Overview *view) {
  OverviewTable *table = NULL;
  size_t group = 0, row = 0;
  int column = 0;

  for (group = 0; group < OVERVIEW_GROUPS; group++) {
    table = &view->tables[group];
    table->widths[OVERVIEW_METRIC_LABEL] = str_cell_width (table->label);
    table->widths[OVERVIEW_REPORT] = table->comparison ? str_cell_width (_(OVERVIEW_REPORT_LABEL)) : 0;
    table->widths[OVERVIEW_WINDOW] = str_cell_width (_(OVERVIEW_WINDOW_LABEL));
    table->widths[OVERVIEW_CHANGE] = str_cell_width (_(OVERVIEW_CHANGE_LABEL));
    for (row = 0; row < table->count; row++) {
      table->widths[OVERVIEW_METRIC_LABEL] = MAX (table->widths[OVERVIEW_METRIC_LABEL], (int) str_cell_width (table->rows[row].label));
      for (column = OVERVIEW_REPORT; column < OVERVIEW_COLUMNS; column++)
        table->widths[column] = MAX (table->widths[column], (int) str_cell_width (table->rows[row].text[column]));
    }
    if (!table->comparison) {
      /* The parsing summary must fit in full beside the Log title. */
      table->widths[OVERVIEW_METRIC_LABEL] = MAX (table->widths[OVERVIEW_METRIC_LABEL],
        (int) (str_cell_width (table->label) + str_cell_width (view->log_summary)) - table->widths[OVERVIEW_REPORT]);
    }
  }
}

/* Determine whether a numeric column is visible in the current layout.
 *
 * On success, non-zero is returned for visible columns.
 * For hidden columns, zero is returned. */
static int
overview_column_visible (const Overview *view, const OverviewTable *table, int column) {
  if (!table->comparison)
    return column == OVERVIEW_REPORT;

  return column == OVERVIEW_REPORT ? view->report : view->compare;
}

/* Measure the width of a table for the selected report/window column set.
 *
 * On success, its display width is returned.
 * For a table without numeric columns, only its label width is returned. */
static int
overview_table_width (const Overview *view, const OverviewTable *table) {
  int column = 0, width = table->widths[OVERVIEW_METRIC_LABEL];

  for (column = OVERVIEW_REPORT; column < OVERVIEW_COLUMNS; column++)
    if (overview_column_visible (view, table, column))
      width += OVERVIEW_CELL_GAP + table->widths[column];

  return width;
}

/* Measure all tables for the selected numeric columns. */
static void
overview_table_widths (Overview *view) {
  size_t group = 0;

  for (group = 0; group < OVERVIEW_GROUPS; group++)
    view->tables[group].width = overview_table_width (view, &view->tables[group]);
}

/* Select adjacent or stacked metric tables, adding log diagnostics when they fit. */
static void
overview_columns (Overview *view, int width) {
  int available = width - OVERVIEW_MARGIN - OVERVIEW_RIGHT_MARGIN;
  OverviewTable *traffic = &view->tables[OVERVIEW_TRAFFIC_GROUP], *content = &view->tables[OVERVIEW_CONTENT_GROUP];

  view->report = 1;
  view->compare = view->available;
  overview_table_widths (view);

  if (traffic->width + OVERVIEW_GUTTER + content->width <= available) {
    view->side_by_side = 1;
    view->log_column = traffic->width + content->width + view->tables[OVERVIEW_LOG_GROUP].width +
      2 * OVERVIEW_GUTTER <= available;
    return;
  }
  if (!view->compare)
    return;

  view->report = 0;
  overview_table_widths (view);
  if (traffic->width + OVERVIEW_GUTTER + content->width <= available) {
    view->side_by_side = 1;
    return;
  }

  view->report = 1;
  overview_table_widths (view);
  if (MAX (traffic->width, content->width) <= available)
    return;

  view->report = 0;
  overview_table_widths (view);
}

/* Spread groups across the terminal while preserving numeric column widths. */
static void
overview_spread_columns (Overview *view, int width) {
  int available = width - OVERVIEW_MARGIN - OVERVIEW_RIGHT_MARGIN, used = 0, extra = 0;
  size_t group = 0, groups = view->log_column ? OVERVIEW_GROUPS : OVERVIEW_LOG_GROUP;
  OverviewTable *table = NULL;

  if (view->side_by_side) {
    for (group = 0; group < groups; group++)
      used += view->tables[group].width;
    used += (groups - 1) * OVERVIEW_GUTTER;
  }

  for (group = 0; group < groups; group++) {
    table = &view->tables[group];
    extra = view->side_by_side ? (available - used) / (int) (groups - group) : available - table->width;
    table->widths[OVERVIEW_METRIC_LABEL] += extra;
    table->width += extra;
    used += extra;
  }
}

/* Render a compact diagnostic with one space between its label and value. */
static void
overview_log_item (WINDOW *win, const OverviewRow *row, int y, int x, int width) {
  int label_width = str_cell_width (row->label);

  overview_text (win, row->label, y, x, width, COLOR_PANEL_DESC);
  overview_text (win, row->text[OVERVIEW_REPORT], y, x + label_width + 1, width - label_width - 1, COLOR_PANEL_DESC);
}

/* Measure or render the compact diagnostics footer, wrapping at whole items.
 *
 * On success, the number of occupied rows is returned.
 * For an empty footer, zero is returned. */
static int
overview_log_footer (WINDOW *win, const Overview *view, int width) {
  const OverviewTable *table = &view->tables[OVERVIEW_LOG_GROUP];
  const OverviewRow *row = NULL;
  int x = OVERVIEW_MARGIN, rows = 0, length = 0;
  size_t i = 0;

  for (i = 0; i <= table->count; i++) {
    row = i < table->count ? &table->rows[i] : NULL;
    length = row ? str_cell_width (row->label) + 1 + str_cell_width (row->text[OVERVIEW_REPORT]) :
      str_cell_width (view->log_summary);
    if (x > OVERVIEW_MARGIN && x + length > width - OVERVIEW_RIGHT_MARGIN) {
      rows++;
      x = OVERVIEW_MARGIN;
    }
    if (win && row)
      overview_log_item (win, row, view->footer_y + rows, x, width - x - OVERVIEW_RIGHT_MARGIN);
    else if (win)
      overview_text (win, view->log_summary, view->footer_y + rows, x,
                     width - x - OVERVIEW_RIGHT_MARGIN, COLOR_PANEL_DESC);
    x += length + OVERVIEW_GUTTER;
  }

  return rows + (x > OVERVIEW_MARGIN);
}

/* Position tables, their controls, and diagnostics for a chosen spacing level. */
static void
overview_rows (Overview *view, int width) {
  int x = OVERVIEW_MARGIN, y = 0, bottom = 0, height = 0;
  size_t group = 0, groups = view->log_column ? OVERVIEW_GROUPS : OVERVIEW_LOG_GROUP;
  OverviewTable *table = NULL;

  view->controls_y = 1 + view->spacious;
  view->period_y = view->controls_y + 1;
  y = view->period_y + 1 + view->spacious;
  for (group = 0; group < groups; group++) {
    table = &view->tables[group];
    table->x = x;
    table->y = y;
    height = 1 + view->spacious + table->count;
    bottom = MAX (bottom, y + height);
    if (view->side_by_side)
      x += table->width + OVERVIEW_GUTTER;
    else
      y += height + view->spacious;
  }

  view->footer_y = bottom + view->spacious;
  view->footer_rows = view->log_column ? 0 : overview_log_footer (NULL, view, width);
  bottom = view->footer_rows ? view->footer_y + view->footer_rows : bottom;
  view->height = bottom;
}

/* Adapt spacing to the terminal, keeping a usable dashboard below the overview. */
static void
overview_layout (Overview *view, int height, int width) {
  int preferred = height - OVERVIEW_MAIN_GAP - MAX_HEIGHT_FOOTER - OVERVIEW_PANEL_ROWS;
  int limit = MAX (height - OVERVIEW_MAIN_GAP - MAX_HEIGHT_FOOTER - 1, 1);
  OverviewTable *traffic = &view->tables[OVERVIEW_TRAFFIC_GROUP], *content = &view->tables[OVERVIEW_CONTENT_GROUP];

  overview_columns (view, width);
  if (MAX (traffic->width, content->width) > width - OVERVIEW_MARGIN - OVERVIEW_RIGHT_MARGIN) {
    view->tiny = 1;
    view->height = MIN (limit, OVERVIEW_TINY_ROWS);
    return;
  }
  overview_spread_columns (view, width);
  view->spacious = 1;
  overview_rows (view, width);
  if (view->height > preferred) {
    view->spacious = 0;
    overview_rows (view, width);
  }
  if (view->height <= limit)
    return;

  /* A short terminal gets an explicit condensed status, never a partially drawn table. */
  view->tiny = 1;
  view->height = MIN (limit, OVERVIEW_TINY_ROWS);
}

/* Render the overview title and right-aligned log source on the same bar. */
static void
overview_render_heading (WINDOW *win, const Overview *view) {
  GColors *color = color_panel_header ();
  int width = getmaxx (win), label_width = str_cell_width (view->heading);
  int source_width = str_cell_width (view->source);
  int available = width - label_width - OVERVIEW_GUTTER - OVERVIEW_MARGIN - OVERVIEW_RIGHT_MARGIN;
  const char *source = view->source;
  size_t skip = 0;

  wattron (win, color->attr | COLOR_PAIR (color->pair->idx));
  mvwhline (win, 0, 0, ' ', width);
  wattroff (win, color->attr | COLOR_PAIR (color->pair->idx));
  overview_text (win, view->heading, 0, OVERVIEW_MARGIN, width - OVERVIEW_MARGIN, COLOR_PANEL_HEADER);
  if (available <= OVERVIEW_GUTTER || !source_width)
    return;

  if (source_width > available) {
    skip = str_cell_prefix (source, source_width - available + OVERVIEW_GUTTER);
    source += skip;
    source_width = str_cell_width (source);
    overview_text (win, "...", 0, width - source_width - OVERVIEW_GUTTER - OVERVIEW_RIGHT_MARGIN,
                   OVERVIEW_GUTTER, COLOR_PANEL_HEADER);
  }
  overview_text (win, source, 0, width - source_width - OVERVIEW_RIGHT_MARGIN, source_width, COLOR_PANEL_HEADER);
}

/* Render the supported presets, marking the selection and keeping keyboard hints visible. */
static void
overview_render_controls (WINDOW *win, const Overview *view) {
  int i = 0, x = OVERVIEW_MARGIN, y = view->controls_y, length = 0, all_width = 0;
  int width = getmaxx (win), hint_width = str_cell_width (_(OVERVIEW_KEYS));
  int note_width = view->compare && !view->report ? str_cell_width (_(OVERVIEW_NARROW_NOTE)) + OVERVIEW_GUTTER : 0;
  const char *label = NULL;
  char selected[COMPARISON_DATE_LEN] = { 0 };

  overview_text (win, _(COMPARE_LABEL), y, x, width, COLOR_OVERALL_PATH);
  x += str_cell_width (_(COMPARE_LABEL)) + OVERVIEW_GUTTER;
  for (i = 0; i <= conf.compare_max_window; i++)
    all_width += strlen (comparison_window_name (i)) + OVERVIEW_CELL_GAP;

  if (x + all_width + hint_width + note_width + OVERVIEW_GUTTER >= width) {
    snprintf (selected, sizeof (selected), "[%s]", comparison_window_name (conf.compare_window));
    overview_text (win, selected, y, x, width - x, COLOR_SELECTED);
    x += str_cell_width (selected) + OVERVIEW_GUTTER;
  } else {
    for (i = 0; i <= conf.compare_max_window; i++) {
      label = comparison_window_name (i);
      length = strlen (label);
      snprintf (selected, sizeof (selected), i == conf.compare_window ? "[%s]" : " %s ", label);
      overview_text (win, selected, y, x, length + OVERVIEW_CELL_GAP,
                     i == conf.compare_window ? COLOR_SELECTED : COLOR_PANEL_DESC);
      x += length + OVERVIEW_CELL_GAP;
    }
  }

  if (note_width && x + note_width + OVERVIEW_GUTTER + hint_width + OVERVIEW_MARGIN < width) {
    overview_text (win, _(OVERVIEW_NARROW_NOTE), y, x + OVERVIEW_GUTTER, note_width, COLOR_PANEL_DESC);
    x += note_width + OVERVIEW_GUTTER;
  }
  overview_text (win, _(OVERVIEW_KEYS), y, MAX (x, width - hint_width - OVERVIEW_MARGIN), hint_width, COLOR_OVERALL_LBLS);
}

/* Explain which period supplies the visible numeric columns. */
static void
overview_render_period (WINDOW *win, const Overview *view) {
  const char *note = NULL;
  int width = getmaxx (win), period_width = str_cell_width (view->period), x = OVERVIEW_MARGIN;

  overview_text (win, view->period, view->period_y, x, width - x, COLOR_OVERALL_LBLS);
  if (!view->available)
    return;

  note = strchr (view->window.current_start, ' ') ?
    _(OVERVIEW_HOUR_NOTE) : _(OVERVIEW_DAY_NOTE);
  x += period_width + OVERVIEW_GUTTER;
  if (x + (int) str_cell_width (note) < width)
    overview_text (win, note, view->period_y, x, width - x, COLOR_PANEL_DESC);
}

/* Render one measured table heading using the panel header colors. */
static void
overview_render_table_heading (WINDOW *win, const Overview *view, const OverviewTable *table) {
  GColors *color = color_panel_header ();
  const char *labels[OVERVIEW_COLUMNS] = {
    table->label, _(OVERVIEW_REPORT_LABEL), _(OVERVIEW_WINDOW_LABEL), _(OVERVIEW_CHANGE_LABEL)
  };
  int x = table->x, column = 0, title_width = str_cell_width (table->label);
  int width = MIN (table->width, getmaxx (win) - table->x - OVERVIEW_RIGHT_MARGIN);

  wattron (win, color->attr | COLOR_PAIR (color->pair->idx));
  mvwhline (win, table->y, x, ' ', width);
  wattroff (win, color->attr | COLOR_PAIR (color->pair->idx));
  overview_text (win, table->label, table->y, x, title_width, COLOR_PANEL_HEADER);
  if (!table->comparison)
    overview_value (win, view->log_summary, table->y, x + title_width + OVERVIEW_CELL_GAP,
                    width - title_width - OVERVIEW_CELL_GAP, COLOR_PANEL_HEADER);
  x += table->widths[OVERVIEW_METRIC_LABEL];
  for (column = OVERVIEW_REPORT; column < OVERVIEW_COLUMNS; column++) {
    if (!table->comparison || !overview_column_visible (view, table, column))
      continue;

    x += OVERVIEW_CELL_GAP;
    overview_value (win, labels[column], table->y, x, table->widths[column], COLOR_PANEL_HEADER);
    x += table->widths[column];
  }
}

/* Render a metric once, with distinct report, selected-period, and change columns. */
static void
overview_render_row (WINDOW *win, const Overview *view, const OverviewTable *table, size_t index) {
  const OverviewRow *row = &table->rows[index];
  int column = 0, x = table->x, y = table->y + 1 + view->spacious + index;
  GColorItem color = COLOR_OVERALL_VALS;

  overview_text (win, row->label, y, x, table->widths[OVERVIEW_METRIC_LABEL], COLOR_OVERALL_LBLS);
  x += table->widths[OVERVIEW_METRIC_LABEL];
  for (column = OVERVIEW_REPORT; column < OVERVIEW_COLUMNS; column++) {
    if (!overview_column_visible (view, table, column))
      continue;

    x += OVERVIEW_CELL_GAP;
    color = column == OVERVIEW_CHANGE ? row->change_color :
      column == OVERVIEW_REPORT ? COLOR_PANEL_DESC : COLOR_OVERALL_VALS;
    if ((column == OVERVIEW_REPORT && !row->total) ||
        (column == OVERVIEW_WINDOW && (!row->comparable || !view->window.current[row->metric])))
      color = COLOR_PANEL_DESC;
    overview_value (win, row->text[column], y, x, table->widths[column], color);
    x += table->widths[column];
  }
}

/* Fit notation help above the keyboard hints without reserving another row. */
static void
overview_render_notes (WINDOW *win, const Overview *view) {
  const char *labels[] = {
    _(OVERVIEW_UNCHANGED), _(OVERVIEW_UNAVAILABLE), _(OVERVIEW_NO_BASELINE)
  };
  size_t i = 0, first = ARRAY_SIZE (labels);
  int x = 0, width = getmaxx (win), length = 0, total = 0;

  if (!view->compare || !view->spacious)
    return;

  /* Keep explanations of missing values first when only some complete notes fit. */
  for (i = ARRAY_SIZE (labels); i > 0; i--) {
    length = str_cell_width (labels[i - 1]) + (total ? OVERVIEW_CELL_GAP : 0);
    if (total + length > width - 2 * OVERVIEW_MARGIN)
      break;

    total += length;
    first = i - 1;
  }

  x = width - OVERVIEW_MARGIN - total;
  for (i = first; i < ARRAY_SIZE (labels); i++) {
    length = str_cell_width (labels[i]);
    overview_text (win, labels[i], view->controls_y - 1, x, length, COLOR_PANEL_DESC);
    x += length + OVERVIEW_CELL_GAP;
  }
}

/* Show a clearly condensed status when the terminal cannot fit complete tables. */
static void
overview_render_tiny (WINDOW *win, const Overview *view) {
  const OverviewTable *table = &view->tables[OVERVIEW_LOG_GROUP];
  int width = getmaxx (win), y = 1;
  size_t i = 0;

  overview_text (win, _(OVERVIEW_RESIZE_NOTE), y++, OVERVIEW_MARGIN, width - OVERVIEW_MARGIN, COLOR_OVERALL_PATH);
  for (i = 0; i < table->count && y < getmaxy (win); i++)
    overview_log_item (win, &table->rows[i], y++, OVERVIEW_MARGIN, width - OVERVIEW_MARGIN - OVERVIEW_RIGHT_MARGIN);
}

/* Release the small per-redraw view model; comparison storage remains owned by the database. */
static void
overview_free (Overview *view) {
  size_t group = 0, row = 0;
  int column = 0;

  for (group = 0; group < OVERVIEW_GROUPS; group++)
    for (row = 0; row < view->tables[group].count; row++)
      for (column = OVERVIEW_REPORT; column < OVERVIEW_COLUMNS; column++)
        free (view->tables[group].rows[row].text[column]);
  free (view->period);
  free (view->heading);
  free (view->source);
  free (view->log_summary);
}

/* Render the terminal overview, keeping report totals and window comparisons on each metric's row. */
void
display_general (WINDOW *win, GHolder *holder, const GRealtimeStats *realtime) {
  Overview view = { 0 };
  size_t group = 0, row = 0, groups = 0;
  int width = getmaxx (stdscr);

  if (conf.compare_window) {
    comparison_snapshot (&view.snapshot);
    view.available = comparison_window (&view.snapshot, conf.compare_window, &view.window);
  }
  overview_tables (&view);
  overview_period_labels (&view);
  overview_heading (&view, holder);
  overview_log (&view, realtime);
  overview_log_summary (&view, realtime);
  overview_measure (&view);
  overview_layout (&view, getmaxy (stdscr), width);
  if (wresize (win, view.height, width) == ERR)
    FATAL ("Unable to resize the terminal overview.");

  werase (win);
  overview_render_heading (win, &view);
  if (view.tiny) {
    overview_render_tiny (win, &view);
    overview_free (&view);
    return;
  }

  overview_render_controls (win, &view);
  overview_render_notes (win, &view);
  overview_render_period (win, &view);
  groups = view.log_column ? OVERVIEW_GROUPS : OVERVIEW_LOG_GROUP;
  for (group = 0; group < groups; group++) {
    overview_render_table_heading (win, &view, &view.tables[group]);
    for (row = 0; row < view.tables[group].count; row++)
      overview_render_row (win, &view, &view.tables[group], row);
  }
  if (!view.log_column)
    overview_log_footer (win, &view, width);
  overview_free (&view);
}
