/**
 * persistence.c -- on-disk persistence functionality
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

#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <dirent.h>
#include <string.h>
#include <sys/stat.h>

#include "persistence.h"
#include "comparison-recent.h"

#include "error.h"
#include "gkhash.h"
#include "labels.h"
#include "lastparse.h"
#include "sort.h"
#include "tpl.h"
#include "util.h"
#include "xmalloc.h"

#ifdef HAVE_GEOLOCATION
#include "geolocation.h"
#endif

#define DB_PROP_APPEND_METHOD   "append_method"
#define DB_PROP_APPEND_PROTOCOL "append_protocol"
#define DB_PROP_VERSION         "version"
/* Separate from the container format: this records geolocation key semantics. */
#define DB_PROP_GEO_KEY_VERSION "geo_key_version"
/* Masked hosts and keyed visitors use separate files until migration completes. */
#define DB_PROP_ANONYMIZE_VERSION "anonymize_version"
#define DB_PROP_ANONYMIZE_LEVEL "anonymize_level"
#define DB_PROP_ANONYMIZE_KEY_HI "anonymize_key_hi"
#define DB_PROP_ANONYMIZE_KEY_LO "anonymize_key_lo"

typedef enum {
  PERSISTED_SETTING_DISABLED,
  PERSISTED_SETTING_ENABLED,
  PERSISTED_SETTING_UNKNOWN,
} GPersistedSetting;

static uint32_t *persisted_dates = NULL;
static uint32_t persisted_dates_len = 0;

/* Determine the path for the given database file.
 *
 * On error, a fatal error is thrown.
 * On success, the databases path string is returned. */
static char *
build_db_path (const char *fn, int anonymized) {
  struct stat info;
  char *rpath = NULL, *path = NULL;
  const char *dbpath = NULL;
  const char *prefix = anonymized && is_anonymized_database (fn) ? ANONYMIZE_DB_PREFIX : "";

  if (!conf.db_path)
    dbpath = DB_PATH;
  else
    dbpath = conf.db_path;

  rpath = realpath (dbpath, NULL);
  if (rpath == NULL)
    FATAL ("Unable to open the specified db path/file '%s'. %s", dbpath, strerror (errno));

  /* sanity check: Is db_path accessible and a directory? */
  if (stat (rpath, &info) != 0)
    FATAL ("Unable to access database path: %s", strerror (errno));
  else if (!(info.st_mode & S_IFDIR))
    FATAL ("Database path is not a directory.");

  path = xmalloc (snprintf (NULL, 0, "%s/%s%s", rpath, prefix, fn) + 1);
  sprintf (path, "%s/%s%s", rpath, prefix, fn);
  free (rpath);

  return path;
}

/* Select a write path using the current database's IP masking mode.
 *
 * On success, the allocated path is returned; invalid paths are fatal. */
static char *
set_db_path (const char *fn) {
  return build_db_path (fn, conf.anonymize_ip);
}

/* Dump to disk the database file and frees its memory. The data is written
 * to a temporary file first and renamed into place so an interrupted write
 * never truncates an existing database. */
/* Set when any database write of the current persist pass fails; the version
 * metadata is then withheld so the dataset is not marked complete. */
static int persist_error = 0;

static void
close_tpl (tpl_node *tn, const char *fn) {
  char *tmp = NULL;

  tmp = xmalloc (snprintf (NULL, 0, "%s.tmp", fn) + 1);
  sprintf (tmp, "%s.tmp", fn);

  if (tpl_dump (tn, TPL_FILE, tmp) != 0 || rename (tmp, fn) != 0) {
    persist_error = 1;
    unlink (tmp);
  }

  tpl_free (tn);
  free (tmp);
}

/* Databases consumed by a migration; removed only after the migrated data
 * has been persisted in the current format. */
static char **migrated_files = NULL;
static uint32_t migrated_files_len = 0;

/* Queue a legacy database file for removal once the migrated data has been
 * persisted in the current format. */
static void
defer_migrated_unlink (const char *path) {
  migrated_files = xrealloc (migrated_files, (migrated_files_len + 1) * sizeof (char *));
  migrated_files[migrated_files_len++] = xstrdup (path);
}

/* Remove all legacy database files consumed by a completed migration. */
static void
unlink_migrated_files (void) {
  uint32_t i;

  for (i = 0; i < migrated_files_len; ++i) {
    unlink (migrated_files[i]);
    free (migrated_files[i]);
  }
  free (migrated_files);
  migrated_files = NULL;
  migrated_files_len = 0;
}

/* Get the on-disk database version of the restored dataset.
 *
 * If no version was persisted, 1 is returned (pre-versioning database).
 * On success, the persisted version is returned. */
static uint32_t
get_db_version (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * db_props = get_hdb (db, MTRC_DB_PROPS);
  khint_t k;

  k = kh_get (si32, db_props, DB_PROP_VERSION);
  if (k == kh_end (db_props))
    return 1;
  return kh_val (db_props, k);
}

/* Get a persisted database property.
 *
 * If the property is found, its value is assigned and non-zero is returned.
 * If the property is absent, 0 is returned. */
static int
get_db_prop (khash_t (si32) *db_props, const char *key, uint32_t *value) {
  khint_t k;

  k = kh_get (si32, db_props, key);
  if (k == kh_end (db_props))
    return 0;

  *value = kh_val (db_props, k);
  return 1;
}

/* Add or replace a persisted database property. */
static void
set_db_prop (khash_t (si32) *db_props, const char *key, uint32_t value) {
  khint_t k;
  int ret = 0;

  k = kh_put (si32, db_props, key, &ret);
  if (ret == -1)
    FATAL ("Unable to store persistence property '%s'.", key);
  if (ret > 0)
    kh_key (db_props, k) = xstrdup (key);

  kh_val (db_props, k) = value;
}

/* Warn that request grouping cannot be validated for a legacy database. */
static void
warn_unknown_request_grouping (void) {
  if (conf.output_stdout || conf.process_and_exit)
    fprintf (stderr, "Warning: %s\n", PERSISTDLG_GROUPING);
}

/* Check whether a persisted grouping setting has a supported value.
 *
 * If the setting is valid, non-zero is returned.
 * If the setting is invalid, 0 is returned. */
static int
valid_persisted_setting (uint32_t setting) {
  return setting == PERSISTED_SETTING_DISABLED ||
    setting == PERSISTED_SETTING_ENABLED || setting == PERSISTED_SETTING_UNKNOWN;
}

/* Validate request-key grouping against the persisted configuration. */
static void
validate_request_grouping (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * db_props = get_hdb (db, MTRC_DB_PROPS);
  uint32_t method = 0, protocol = 0;
  int has_method, has_protocol;

  has_method = get_db_prop (db_props, DB_PROP_APPEND_METHOD, &method);
  has_protocol = get_db_prop (db_props, DB_PROP_APPEND_PROTOCOL, &protocol);

  if (!has_method && !has_protocol) {
    set_db_prop (db_props, DB_PROP_APPEND_METHOD, PERSISTED_SETTING_UNKNOWN);
    set_db_prop (db_props, DB_PROP_APPEND_PROTOCOL, PERSISTED_SETTING_UNKNOWN);
    warn_unknown_request_grouping ();
    return;
  }

  if (!has_method || !has_protocol || !valid_persisted_setting (method) ||
      !valid_persisted_setting (protocol))
    FATAL ("Invalid request-grouping metadata in the persisted database.");

  if (method == PERSISTED_SETTING_UNKNOWN || protocol == PERSISTED_SETTING_UNKNOWN) {
    warn_unknown_request_grouping ();
    return;
  }

  if (method == (uint32_t) conf.append_method && protocol == (uint32_t) conf.append_protocol)
    return;

  FATAL ("Persisted request grouping does not match the current configuration. "
         "The database uses --http-method=%s and --http-protocol=%s, while the "
         "current configuration uses --http-method=%s and --http-protocol=%s. "
         "Restore with matching values, or rebuild the database in an empty "
         "--db-path using the desired values.",
         method ? "yes" : "no", protocol ? "yes" : "no",
         conf.append_method ? "yes" : "no", conf.append_protocol ? "yes" : "no");
}

/* Check whether restored request-grouping metadata is unknown.
 *
 * If either grouping setting is unknown, non-zero is returned.
 * If both settings are known, 0 is returned. */
int
persisted_request_grouping_unknown (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * db_props = get_hdb (db, MTRC_DB_PROPS);
  uint32_t method = 0, protocol = 0;

  get_db_prop (db_props, DB_PROP_APPEND_METHOD, &method);
  get_db_prop (db_props, DB_PROP_APPEND_PROTOCOL, &protocol);

  return method == PERSISTED_SETTING_UNKNOWN || protocol == PERSISTED_SETTING_UNKNOWN;
}

/* Persist a grouping setting unless its legacy value is unknown. */
static void
persist_request_grouping (khash_t (si32) *db_props, const char *key, uint32_t value) {
  uint32_t stored = 0;

  if (get_db_prop (db_props, key, &stored) && stored == PERSISTED_SETTING_UNKNOWN)
    return;

  set_db_prop (db_props, key, value);
}

#ifdef HAVE_GEOLOCATION
/* Filter legacy geolocation only when its identity format was not recorded. */
static void
restore_geo_key_format (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * db_props = get_hdb (db, MTRC_DB_PROPS);
  uint32_t version = 0;

  if (!ht_module_is_initialized (GEO_LOCATION))
    return;

  if (get_db_prop (db_props, DB_PROP_GEO_KEY_VERSION, &version)) {
    if (version != GEO_KEY_VERSION)
      FATAL ("Unsupported persisted geolocation key version: %u.", version);
    return;
  }

  discard_legacy_geo_cities ();
}
#endif

/* Given a database filename, restore a string key, uint32_t value back to the
 * storage */
static void
restore_global_si08 (khash_t (si08) *hash, const char *fn) {
  tpl_node *tn;
  char *key = NULL;
  char fmt[] = "A(sv)";
  uint16_t val;

  tn = tpl_map (fmt, &key, &val);
  tpl_load (tn, TPL_FILE, fn);
  while (tpl_unpack (tn, 1) > 0) {
    ins_si08 (hash, key, val);
    free (key);
  }
  tpl_free (tn);
}

/* Given a hash and a filename, persist to disk a string key, uint32_t value */
static void
persist_global_si08 (khash_t (si08) *hash, const char *fn) {
  tpl_node *tn;
  khint_t k;
  const char *key = NULL;
  char fmt[] = "A(sv)";
  uint16_t val;

  if (!hash || kh_size (hash) == 0)
    return;

  tn = tpl_map (fmt, &key, &val);
  for (k = 0; k < kh_end (hash); ++k) {
    if (!kh_exist (hash, k) || (!(key = kh_key (hash, k))))
      continue;
    val = kh_value (hash, k);
    tpl_pack (tn, 1);
  }

  close_tpl (tn, fn);
}

/* Given a database filename, restore a string key, uint32_t value back to the
 * storage */
static void
restore_global_si32 (khash_t (si32) *hash, const char *fn) {
  tpl_node *tn;
  char *key = NULL;
  char fmt[] = "A(su)";
  uint32_t val;

  tn = tpl_map (fmt, &key, &val);
  tpl_load (tn, TPL_FILE, fn);
  while (tpl_unpack (tn, 1) > 0) {
    ins_si32 (hash, key, val);
    free (key);
  }
  tpl_free (tn);
}

/* Given a hash and a filename, persist to disk a string key, uint32_t value */
static void
persist_global_si32 (khash_t (si32) *hash, const char *fn) {
  tpl_node *tn;
  khint_t k;
  const char *key = NULL;
  char fmt[] = "A(su)";
  uint32_t val;

  if (!hash || kh_size (hash) == 0)
    return;

  tn = tpl_map (fmt, &key, &val);
  for (k = 0; k < kh_end (hash); ++k) {
    if (!kh_exist (hash, k) || (!(key = kh_key (hash, k))))
      continue;
    val = kh_value (hash, k);
    tpl_pack (tn, 1);
  }

  close_tpl (tn, fn);
}

/* Restore a string key, string value database back to the storage. */
static void
restore_global_ss32 (khash_t (ss32) *hash, const char *fn) {
  tpl_node *tn;
  char *key = NULL, *val = NULL;
  char fmt[] = "A(ss)";
  khint_t k;
  int ret = 0;

  tn = tpl_map (fmt, &key, &val);
  tpl_load (tn, TPL_FILE, fn);
  while (tpl_unpack (tn, 1) > 0) {
    k = kh_put (ss32, hash, key, &ret);
    if (ret > 0) {
      kh_key (hash, k) = xstrdup (key);
      kh_val (hash, k) = xstrdup (val);
    }
    free (key);
    free (val);
  }
  tpl_free (tn);
}

/* Persist to disk a string key, string value hash. */
static void
persist_global_ss32 (khash_t (ss32) *hash, const char *fn) {
  tpl_node *tn;
  khint_t k;
  const char *key = NULL, *val = NULL;
  char fmt[] = "A(ss)";

  if (!hash || kh_size (hash) == 0)
    return;

  tn = tpl_map (fmt, &key, &val);
  for (k = 0; k < kh_end (hash); ++k) {
    if (!kh_exist (hash, k) || !(key = kh_key (hash, k)) || !(val = kh_value (hash, k)))
      continue;
    tpl_pack (tn, 1);
  }

  close_tpl (tn, fn);
}

/* Given a filename, ensure we have a valid return path
 *
 * On error, NULL is returned.
 * On success, the valid path is returned */
static char *
check_restore_path (const char *fn) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  char *path = build_db_path (fn, db->anonymize.restored_level != 0);
  if (access (path, F_OK) != -1)
    return path;

  LOG_DEBUG (("DB file %s doesn't exist. %s\n", path, strerror (errno)));
  free (path);
  return NULL;
}

static char *
build_filename (const char *type, const char *modstr, const char *mtrstr) {
  char *fn = xmalloc (snprintf (NULL, 0, "%s_%s_%s.db", type, modstr, mtrstr) + 1);
  sprintf (fn, "%s_%s_%s.db", type, modstr, mtrstr);
  return fn;
}

/* Get the database filename given a module and a metric.
 *
 * On error, a fatal error is triggered.
 * On success, the filename is returned */
static char *
get_filename (GModule module, GKHashMetric mtrc) {
  const char *mtrstr, *modstr, *type;
  char *fn = NULL;

  if (!(mtrstr = get_mtr_str (mtrc.metric.storem)))
    FATAL ("Unable to allocate metric name.");
  if (!(modstr = get_module_str (module)))
    FATAL ("Unable to allocate module name.");
  if (!(type = get_mtr_type_str (mtrc.type)))
    FATAL ("Unable to allocate module name.");

  fn = build_filename (type, modstr, mtrstr);

  return fn;
}

/* Check if the given date can be inserted based on how many dates we need to
 * keep conf.keep_last.
 *
 * Returns -1 if it fails to insert the date.
 * Returns 1 if the date exists.
 * Returns 2 if the date shouldn't be inserted.
 * On success or if the date is inserted 0 is returned */
static int
insert_restored_date (uint32_t date) {
  uint32_t i, len = 0;

  /* no keep last, simply insert the restored date to our storage */
  if (!conf.keep_last || persisted_dates_len < conf.keep_last)
    return ht_insert_date (date);

  len = MIN (persisted_dates_len, conf.keep_last);
  for (i = 0; i < len; ++i)
    if (persisted_dates[i] == date)
      return ht_insert_date (date);
  return 2;
}

/* Given a database filename, restore a string key, uint32_t value back to
 * the storage */
static int
restore_si32 (GSMetric metric, const char *path, int module) {
  khash_t (si32) * hash = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(su))";
  int date = 0, ret = 0;
  char *key = NULL;
  uint32_t val = 0;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, metric)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      ins_si32 (hash, key, val);
      free (key);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a database filename, restore a string key, uint32_t value back to
 * the storage */
static int
migrate_si32_to_ii32 (GSMetric metric, const char *path, int module) {
  khash_t (ii32) * hash = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(su))";
  int date = 0, ret = 0;
  char *key = NULL;
  uint32_t val = 0;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, metric)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      ins_ii32 (hash, djb2 ((const unsigned char *) key), val);
      free (key);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Parse a legacy "DATE|HOST|AGENT" unique visitor key into a fingerprint.
 * v1 keys carry the raw user agent while v2 keys carry the agent hash as a
 * hex string.
 *
 * On error, 0 is returned.
 * On success, the visitor fingerprint is returned. */
static uint64_t
legacy_uniq_key_fingerprint (const char *key, uint32_t dbver) {
  const char *host = NULL, *agent = NULL;
  char *hostcp = NULL;
  size_t len = 0;
  uint32_t agent_hash = 0;
  uint64_t fp = 0;

  if (!key || !(host = strchr (key, '|')) || !(agent = strchr (host + 1, '|')))
    return 0;
  host++;

  if (dbver >= 2)
    agent_hash = (uint32_t) strtoul (agent + 1, NULL, 16);
  else
    agent_hash = djb2 ((const unsigned char *) (agent + 1));

  len = agent - host;
  hostcp = xmalloc (len + 1);
  memcpy (hostcp, host, len);
  hostcp[len] = '\0';

  fp = anonymize_visitor (visitor_fingerprint (hostcp, agent_hash));
  free (hostcp);

  return fp;
}

/* Load the set of VISITORS data keys per date straight from the legacy
 * keymap database, keyed as (date << 32 | data key). Used to tell the data
 * key member of a legacy uniqmap pair from the visitor member.
 *
 * If there is nothing to read, NULL is returned.
 * On success, the newly allocated set is returned. */
static
khash_t (u648) *
load_visitors_data_keys (void) {
  tpl_node *tn = NULL;
  char *fn = NULL, *path = NULL;
  char fmt[] = "A(iA(uu))";
  const char *modstr = NULL;
  int date = 0;
  uint32_t key = 0, val = 0;
  khash_t (u648) * dkeys = NULL;

  if (!(modstr = get_module_str (VISITORS)))
    FATAL ("Unable to allocate module name.");

  fn = build_filename ("II32", modstr, "MTRC_KEYMAP");
  path = check_restore_path (fn);
  free (fn);
  if (!path)
    return NULL;

  if (!(tn = tpl_map (fmt, &date, &key, &val))) {
    free (path);
    return NULL;
  }

  dkeys = kh_init (u648);
  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    while (tpl_unpack (tn, 2) > 0)
      ins_u648 (dkeys, ((uint64_t) date << 32) | val);
  }
  tpl_free (tn);
  free (path);

  return dkeys;
}

/* Determine whether a legacy uniqmap pair member can be a VISITORS data key
 * for the given date, using the restored keymap when available and the
 * sequence bound otherwise.
 *
 * If the member can be a data key, non-zero is returned.
 * Otherwise, 0 is returned. */
static int
is_visitors_dkey (khash_t (u648) *dkeys, uint32_t date, uint32_t member, uint32_t vseq) {
  if (dkeys)
    return kh_get (u648, dkeys, ((uint64_t) date << 32) | member) != kh_end (dkeys);
  return member <= vseq;
}

/* Build the set of counted visitor sequences per date from the legacy
 * VISITORS module uniqmap. Each of its pairs holds one of the date's data
 * keys and a counted visitor sequence; any pair member that cannot be a
 * data key identifies a counted visitor, and when both members could be
 * either, both are marked to stay on the safe side.
 *
 * If there is nothing to read, NULL is returned.
 * On success, a set keyed by (date << 32 | visitor sequence) is returned. */
static
khash_t (u648) *
load_counted_visitors (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * seqs = get_hdb (db, MTRC_SEQS);
  khash_t (u648) * counted = NULL, *dkeys = NULL;
  tpl_node *tn = NULL;
  char *fn = NULL, *path = NULL;
  char fmt[] = "A(iA(Uv))";
  const char *modstr = NULL;
  int date = 0, hi_data = 0, lo_data = 0;
  uint64_t key;
  uint16_t val = 0;
  uint32_t hi = 0, lo = 0, vseq = 0;

  if (!(modstr = get_module_str (VISITORS)))
    FATAL ("Unable to allocate module name.");

  fn = build_filename ("U648", modstr, "MTRC_UNIQMAP");
  path = check_restore_path (fn);
  free (fn);
  if (!path)
    return NULL;

  if (!(tn = tpl_map (fmt, &date, &key, &val))) {
    free (path);
    return NULL;
  }

  vseq = get_si32 (seqs, modstr);
  dkeys = load_visitors_data_keys ();
  counted = kh_init (u648);

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    while (tpl_unpack (tn, 2) > 0) {
      u64decode (key, &hi, &lo);
      hi_data = is_visitors_dkey (dkeys, date, hi, vseq);
      lo_data = is_visitors_dkey (dkeys, date, lo, vseq);

      if (hi_data && !lo_data) {
        ins_u648 (counted, ((uint64_t) date << 32) | lo);
      } else if (lo_data && !hi_data) {
        ins_u648 (counted, ((uint64_t) date << 32) | hi);
      } else {
        /* either member could be the visitor, mark both */
        ins_u648 (counted, ((uint64_t) date << 32) | hi);
        ins_u648 (counted, ((uint64_t) date << 32) | lo);
      }
    }
  }
  tpl_free (tn);
  free (path);

  if (dkeys)
    kh_destroy (u648, dkeys);

  return counted;
}

/* Migrate a legacy string keyed unique visitors database into fingerprint
 * keyed storage, marking visitors as counted according to the legacy
 * VISITORS uniqmap; the per-date visitors counters are rebuilt separately
 * by the VISITORS uniqmap migration.
 *
 * On error, 1 is returned.
 * On success, 0 is returned. */
static int
migrate_unique_keys (const char *path, uint32_t dbver) {
  khash_t (u6432) * hash = NULL;
  khash_t (u648) * counted = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(su))";
  int date = 0, ret = 0, is_new = 0;
  char *key = NULL;
  khint_t k;
  uint64_t fp = 0;
  uint32_t val = 0, sval = 0;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  counted = load_counted_visitors ();

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (-1, date, MTRC_UNIQUE_KEYS)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      if ((fp = legacy_uniq_key_fingerprint (key, dbver)) != 0) {
        sval = val;
        /* conservative: a phantom mark only suppresses a future first
         * count, matching what the legacy encoding would have done */
        if (counted && kh_get (u648, counted, ((uint64_t) date << 32) | val) != kh_end (counted))
          sval |= VISITOR_COUNTED_BIT;

        k = kh_put (u6432, hash, fp, &is_new);
        if (is_new > 0)
          kh_val (hash, k) = sval;
      }
      free (key);
    }
  }
  tpl_free (tn);

  if (counted)
    kh_destroy (u648, counted);

  return 0;
}

/* Migrate a legacy order-normalized uniqmap database into the ordered pair
 * encoding. The legacy encoding put the larger member in the high word, so
 * when both members are plausible for either position, both orientations
 * are kept; this avoids recounting a visitor that was already counted.
 *
 * On error, 1 is returned.
 * On success, 0 is returned. */
static int
migrate_uniqmap (GModule module, const char *path) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * seqs = get_hdb (db, MTRC_SEQS);
  khash_t (u648) * hash = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(Uv))";
  const char *modstr = NULL;
  int date = 0, ret = 0;
  uint64_t key;
  uint16_t val = 0;
  uint32_t hi = 0, lo = 0, mseq = 0, useq = 0;

  if (!(modstr = get_module_str (module)))
    FATAL ("Unable to allocate module name.");

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  mseq = get_si32 (seqs, modstr);
  useq = get_si32 (seqs, "ht_unique_keys");

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, MTRC_UNIQMAP)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      u64decode (key, &hi, &lo);
      /* ordered encoding holds the data key in the high word and the
       * visitor sequence in the low word */
      if (hi <= mseq && lo <= useq)
        ins_u648 (hash, u64encode (hi, lo));
      if (lo <= mseq && hi <= useq && hi != lo)
        ins_u648 (hash, u64encode (lo, hi));
    }
  }
  tpl_free (tn);

  return 0;
}

/* Migrate the legacy VISITORS uniqmap. The reported visitors total is
 * decoupled from the pair set: the per-date counters take the exact legacy
 * pair count, while the pair set itself (kept only under an hour/minute
 * date specificity) holds every plausible orientation so an already seen
 * pair is never recounted, even when a visitor sequence numerically equals
 * another valid data key.
 *
 * On error, 1 is returned.
 * On success, 0 is returned. */
static int
migrate_visitors_uniqmap (const char *path) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * seqs = get_hdb (db, MTRC_SEQS);
  khash_t (u648) * hash = NULL;
  khash_t (ii32) * cnt = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(Uv))";
  const char *modstr = NULL;
  int date = 0, ret = 0, keep_pairs = 0;
  uint64_t key;
  uint16_t val = 0;
  uint32_t hi = 0, lo = 0, mseq = 0, useq = 0, entries = 0;

  if (!(modstr = get_module_str (VISITORS)))
    FATAL ("Unable to allocate module name.");

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  mseq = get_si32 (seqs, modstr);
  useq = get_si32 (seqs, "ht_unique_keys");
  keep_pairs = !module_vkey_data (VISITORS);

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(cnt = get_hash (-1, date, MTRC_CNT_VISITORS)))
      break;
    hash = get_hash (VISITORS, date, MTRC_UNIQMAP);

    entries = 0;
    while (tpl_unpack (tn, 2) > 0) {
      entries++;
      if (!keep_pairs || !hash)
        continue;

      u64decode (key, &hi, &lo);
      if (hi <= mseq && lo <= useq)
        ins_u648 (hash, u64encode (hi, lo));
      if (lo <= mseq && hi <= useq && hi != lo)
        ins_u648 (hash, u64encode (lo, hi));
    }

    /* each legacy pair incremented exactly one visitors row, so the exact
     * legacy pair count is the date's visitors total */
    ins_ii32 (cnt, 1, entries);
  }
  tpl_free (tn);

  return 0;
}

/* Given a hash and a filename, persist to disk a string key, uint32_t value */
static int
persist_si32 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);

  khash_t (si32) * hash = NULL;
  tpl_node *tn = NULL;
  int date = 0;
  char fmt[] = "A(iA(su))";
  uint32_t val = 0;
  const char *key = NULL;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, metric)))
      return -1;
    kh_foreach (hash, key, val, { tpl_pack (tn, 2); });
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}

/* Field width classes for projecting the merged metrics table onto the
 * legacy per-metric database files. */
enum {
  IMTV_FIELD_U32,
  IMTV_FIELD_U64,
  IMTV_FIELD_U08,
};

/* *INDENT-OFF* */
/* Legacy per-metric database files backing the merged MTRC_METRICS table.
 * Keeping this projection preserves on-disk compatibility with databases
 * persisted before the per-metric tables were merged. */
static const struct {
  GSMetric metric;
  const char *type;
  int kind;
} imtv_fields[] = {
  { MTRC_HITS      , "II32" , IMTV_FIELD_U32 } ,
  { MTRC_VISITORS  , "II32" , IMTV_FIELD_U32 } ,
  { MTRC_ROOT      , "II32" , IMTV_FIELD_U32 } ,
  { MTRC_BW        , "IU64" , IMTV_FIELD_U64 } ,
  { MTRC_CUMTS     , "IU64" , IMTV_FIELD_U64 } ,
  { MTRC_MAXTS     , "IU64" , IMTV_FIELD_U64 } ,
  { MTRC_METHODS   , "II08" , IMTV_FIELD_U08 } ,
  { MTRC_PROTOCOLS , "II08" , IMTV_FIELD_U08 } ,
};
/* *INDENT-ON* */

/* Extract the uint32_t field for the given metric from a merged entry.
 *
 * If the field is present, non-zero is returned and the value is set.
 * If the field is absent, 0 is returned. */
static int
imtv_u32_field (const GKMetricVals *mv, GSMetric metric, uint32_t *val) {
  switch (metric) {
  case MTRC_HITS:
    *val = mv->hits;
    break;
  case MTRC_VISITORS:
    *val = mv->visitors;
    break;
  case MTRC_ROOT:
    *val = mv->root;
    break;
  default:
    return 0;
  }
  return *val != 0;
}

/* Extract the uint64_t field for the given metric from a merged entry.
 * Bandwidth and cumulative time can hold a present zero value, hence their
 * presence is carried by the touched bits.
 *
 * If the field is present, non-zero is returned and the value is set.
 * If the field is absent, 0 is returned. */
static int
imtv_u64_field (const GKMetricVals *mv, GSMetric metric, uint64_t *val) {
  switch (metric) {
  case MTRC_BW:
    *val = mv->bw;
    return (mv->touched & METRIC_TOUCHED_BW) != 0;
  case MTRC_CUMTS:
    *val = mv->cumts;
    return (mv->touched & METRIC_TOUCHED_CUMTS) != 0;
  case MTRC_MAXTS:
    *val = mv->maxts;
    return mv->maxts != 0;
  default:
    return 0;
  }
}

/* Extract the uint8_t field for the given metric from a merged entry.
 *
 * If the field is present, non-zero is returned and the value is set.
 * If the field is absent, 0 is returned. */
static int
imtv_u08_field (const GKMetricVals *mv, GSMetric metric, uint16_t *val) {
  switch (metric) {
  case MTRC_METHODS:
    *val = mv->meth;
    break;
  case MTRC_PROTOCOLS:
    *val = mv->proto;
    break;
  default:
    return 0;
  }
  return *val != 0;
}

/* Set the uint32_t field for the given metric on a merged entry. */
static void
imtv_set_u32_field (GKMetricVals *mv, GSMetric metric, uint32_t val) {
  switch (metric) {
  case MTRC_HITS:
    mv->hits = val;
    break;
  case MTRC_VISITORS:
    mv->visitors = val;
    break;
  case MTRC_ROOT:
    mv->root = val;
    break;
  default:
    break;
  }
}

/* Set the uint64_t field for the given metric on a merged entry. */
static void
imtv_set_u64_field (GKMetricVals *mv, GSMetric metric, uint64_t val) {
  switch (metric) {
  case MTRC_BW:
    mv->bw = val;
    mv->touched |= METRIC_TOUCHED_BW;
    break;
  case MTRC_CUMTS:
    mv->cumts = val;
    mv->touched |= METRIC_TOUCHED_CUMTS;
    break;
  case MTRC_MAXTS:
    mv->maxts = val;
    break;
  default:
    break;
  }
}

/* Set the uint8_t field for the given metric on a merged entry. */
static void
imtv_set_u08_field (GKMetricVals *mv, GSMetric metric, uint8_t val) {
  switch (metric) {
  case MTRC_METHODS:
    mv->meth = val;
    break;
  case MTRC_PROTOCOLS:
    mv->proto = val;
    break;
  default:
    break;
  }
}

/* Given a database filename, restore a uint32_t key, string value back to
 * the merged metrics storage */
static int
migrate_is32_to_ii08 (GSMetric metric, const char *path, int module) {
  khash_t (imtv) * hash = NULL;
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si08) * mtpr = get_hdb (db, MTRC_METH_PROTO);
  GKMetricVals *mv = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(us))";
  int date = 0, ret = 0;
  uint32_t key = 0;
  char *val = NULL;
  khint_t k;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, MTRC_METRICS)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      k = kh_get (si08, mtpr, val);
      /* key found, return current value */
      if (k == kh_end (mtpr)) {
        free (val);
        continue;
      }
      if ((mv = ins_imtv (hash, key)))
        imtv_set_u08_field (mv, metric, kh_val (mtpr, k));
      free (val);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Recognize mapped hosts saved before the anonymization version changed. */
static void
restore_host_mask_version (GAnonymize *policy, const char *host) {
  struct in6_addr addr = { 0 };

  if (policy->version != ANONYMIZE_VERSION_LEGACY)
    return;

  /* The original IPv6 mask could never produce a mapped host label. */
  if (inet_pton (AF_INET6, host, &addr) == 1 && IN6_IS_ADDR_V4MAPPED (&addr))
    policy->version = ANONYMIZE_VERSION;
}

/* Restore string values indexed by unsigned integer keys.
 *
 * On success, 0 is returned.
 * On failure to map the database format, 1 is returned. */
static int
restore_is32 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (is32) * hash = NULL;
  tpl_node *tn = NULL;
  char fmt[] = "A(iA(us))";
  int date = 0, ret = 0;
  uint32_t key = 0;
  char *val = NULL, *dupval = NULL;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, metric)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      if (module == HOSTS && metric == MTRC_DATAMAP)
        restore_host_mask_version (&db->anonymize, val);

      dupval = xstrdup (val);
      if (ins_is32 (hash, key, dupval) != 0)
        free (dupval);
      free (val);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a hash and a filename, persist to disk a uint32_t key, string value */
static int
persist_is32 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (is32) * hash = NULL;
  tpl_node *tn = NULL;
  int date = 0;
  char fmt[] = "A(iA(us))";
  char *val = NULL;
  uint32_t key = 0;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, metric)))
      return -1;
    kh_foreach (hash, key, val, { tpl_pack (tn, 2); });
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}


/* Given a database filename, restore a uint32_t key, uint32_t value back to
 * the storage */
static int
restore_ii32 (GSMetric metric, const char *path, int module) {
  khash_t (ii32) * hash = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(uu))";
  int date = 0, ret = 0;
  uint32_t key = 0, val = 0;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, metric)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      ins_ii32 (hash, key, val);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a hash and a filename, persist to disk a uint32_t key, uint32_t value */
static int
persist_ii32 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (ii32) * hash = NULL;
  tpl_node *tn = NULL;
  int date = 0;
  char fmt[] = "A(iA(uu))";
  uint32_t key = 0, val = 0;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, metric)))
      return -1;
    kh_foreach (hash, key, val, { tpl_pack (tn, 2); });
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}

/* Given a database filename, restore a uint64_t key set back to the storage.
 * The on-disk value byte is legacy filler and is ignored. */
static int
restore_u648 (GSMetric metric, const char *path, int module) {
  khash_t (u648) * hash = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(Uv))";
  int date = 0, ret = 0;
  uint64_t key;
  uint16_t val = 0;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, metric)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      ins_u648 (hash, key);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a hash and a filename, persist to disk a uint64_t key set. A constant
 * value byte of 1 is written to keep the legacy on-disk format. */
static int
persist_u648 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (u648) * hash = NULL;
  tpl_node *tn = NULL;
  khint_t k;
  int date = 0;
  uint32_t entries = 0;
  char fmt[] = "A(iA(Uv))";
  uint64_t key;
  uint16_t val = 1;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, metric)))
      return -1;
    for (k = kh_begin (hash); k != kh_end (hash); ++k) {
      if (!kh_exist (hash, k))
        continue;
      key = kh_key (hash, k);
      entries++;
      tpl_pack (tn, 2);
    }
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */

  /* modules that count visitors off the visitor key hold no uniqmap entries;
   * skip writing an empty database file for them */
  if (entries == 0) {
    tpl_free (tn);
    return 0;
  }
  close_tpl (tn, path);

  return 0;
}

/* Given a legacy database filename, restore uint32_t key/value pairs back
 * into the corresponding merged metrics field.
 *
 * On error, 1 is returned.
 * On success, 0 is returned */
static int
restore_imtv_u32 (GSMetric metric, const char *path, int module) {
  khash_t (imtv) * hash = NULL;
  GKMetricVals *mv = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(uu))";
  int date = 0, ret = 0;
  uint32_t key = 0, val = 0;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, MTRC_METRICS)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      if ((mv = ins_imtv (hash, key)))
        imtv_set_u32_field (mv, metric, val);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a legacy database filename, restore uint32_t key, uint64_t value
 * pairs back into the corresponding merged metrics field.
 *
 * On error, 1 is returned.
 * On success, 0 is returned */
static int
restore_imtv_u64 (GSMetric metric, const char *path, int module) {
  khash_t (imtv) * hash = NULL;
  GKMetricVals *mv = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(uU))";
  int date = 0, ret = 0;
  uint32_t key = 0;
  uint64_t val = 0;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, MTRC_METRICS)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      if ((mv = ins_imtv (hash, key)))
        imtv_set_u64_field (mv, metric, val);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a legacy database filename, restore uint32_t key, uint8_t value
 * pairs back into the corresponding merged metrics field.
 *
 * On error, 1 is returned.
 * On success, 0 is returned */
static int
restore_imtv_u08 (GSMetric metric, const char *path, int module) {
  khash_t (imtv) * hash = NULL;
  GKMetricVals *mv = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(uv))";
  int date = 0, ret = 0;
  uint32_t key = 0;
  uint16_t val = 0;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, MTRC_METRICS)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      if ((mv = ins_imtv (hash, key)))
        imtv_set_u08_field (mv, metric, val);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Persist a uint32_t field of the merged metrics table in the legacy
 * per-metric file format.
 *
 * On error, 1 or -1 is returned.
 * On success, 0 is returned */
static int
persist_imtv_u32 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (imtv) * hash = NULL;
  tpl_node *tn = NULL;
  khint_t k;
  int date = 0;
  char fmt[] = "A(iA(uu))";
  uint32_t key = 0, val = 0;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, MTRC_METRICS)))
      return -1;
    for (k = kh_begin (hash); k != kh_end (hash); ++k) {
      if (!kh_exist (hash, k) || !imtv_u32_field (&kh_val (hash, k), metric, &val))
        continue;
      key = kh_key (hash, k);
      tpl_pack (tn, 2);
    }
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}

/* Persist a uint64_t field of the merged metrics table in the legacy
 * per-metric file format.
 *
 * On error, 1 or -1 is returned.
 * On success, 0 is returned */
static int
persist_imtv_u64 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (imtv) * hash = NULL;
  tpl_node *tn = NULL;
  khint_t k;
  int date = 0;
  char fmt[] = "A(iA(uU))";
  uint32_t key = 0;
  uint64_t val = 0;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, MTRC_METRICS)))
      return -1;
    for (k = kh_begin (hash); k != kh_end (hash); ++k) {
      if (!kh_exist (hash, k) || !imtv_u64_field (&kh_val (hash, k), metric, &val))
        continue;
      key = kh_key (hash, k);
      tpl_pack (tn, 2);
    }
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}

/* Persist a uint8_t field of the merged metrics table in the legacy
 * per-metric file format.
 *
 * On error, 1 or -1 is returned.
 * On success, 0 is returned */
static int
persist_imtv_u08 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (imtv) * hash = NULL;
  tpl_node *tn = NULL;
  khint_t k;
  int date = 0;
  char fmt[] = "A(iA(uv))";
  uint32_t key = 0;
  uint16_t val = 0;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, MTRC_METRICS)))
      return -1;
    for (k = kh_begin (hash); k != kh_end (hash); ++k) {
      if (!kh_exist (hash, k) || !imtv_u08_field (&kh_val (hash, k), metric, &val))
        continue;
      key = kh_key (hash, k);
      tpl_pack (tn, 2);
    }
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}

/* Restore the merged metrics table from the legacy per-metric database
 * files. */
static void
restore_imtv (GModule module) {
  const char *modstr = NULL, *mtrstr = NULL;
  char *fn = NULL, *path = NULL;
  size_t i = 0;

  if (!(modstr = get_module_str (module)))
    FATAL ("Unable to allocate module name.");

  for (i = 0; i < ARRAY_SIZE (imtv_fields); ++i) {
    if (!(mtrstr = get_mtr_str (imtv_fields[i].metric)))
      FATAL ("Unable to allocate metric name.");

    fn = build_filename (imtv_fields[i].type, modstr, mtrstr);
    path = check_restore_path (fn);
    free (fn);
    if (!path)
      continue;

    switch (imtv_fields[i].kind) {
    case IMTV_FIELD_U32:
      restore_imtv_u32 (imtv_fields[i].metric, path, module);
      break;
    case IMTV_FIELD_U64:
      restore_imtv_u64 (imtv_fields[i].metric, path, module);
      break;
    case IMTV_FIELD_U08:
      restore_imtv_u08 (imtv_fields[i].metric, path, module);
      break;
    }
    free (path);
  }
}

/* Persist the merged metrics table as the legacy per-metric database
 * files. */
static void
persist_imtv (GModule module) {
  const char *modstr = NULL, *mtrstr = NULL;
  char *fn = NULL, *path = NULL;
  size_t i = 0;
  int ret = 0;

  if (!(modstr = get_module_str (module)))
    FATAL ("Unable to allocate module name.");

  for (i = 0; i < ARRAY_SIZE (imtv_fields); ++i) {
    if (!(mtrstr = get_mtr_str (imtv_fields[i].metric)))
      FATAL ("Unable to allocate metric name.");

    fn = build_filename (imtv_fields[i].type, modstr, mtrstr);
    path = set_db_path (fn);
    free (fn);

    switch (imtv_fields[i].kind) {
    case IMTV_FIELD_U32:
      ret = persist_imtv_u32 (imtv_fields[i].metric, path, module);
      break;
    case IMTV_FIELD_U64:
      ret = persist_imtv_u64 (imtv_fields[i].metric, path, module);
      break;
    case IMTV_FIELD_U08:
      ret = persist_imtv_u08 (imtv_fields[i].metric, path, module);
      break;
    }

    if (ret != 0)
      persist_error = 1;
    free (path);
  }
}

/* Given a database filename, restore a uint64_t key, uint32_t value back to
 * the storage */
static int
restore_u6432 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (u6432) * hash = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(Uu))";
  int date = 0, ret = 0;
  uint64_t key;
  uint32_t val = 0;
  khint_t k;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, metric)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      if (conf.anonymize_ip && !db->anonymize.restored_level)
        key = anonymize_visitor (key);
      k = kh_put (u6432, hash, key, &ret);
      if (ret > 0)
        kh_val (hash, k) = val;
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a hash and a filename, persist to disk a uint64_t key, uint32_t
 * value */
static int
persist_u6432 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (u6432) * hash = NULL;
  tpl_node *tn = NULL;
  khint_t k;
  int date = 0;
  char fmt[] = "A(iA(Uu))";
  uint64_t key;
  uint32_t val = 0;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, metric)))
      return -1;
    for (k = kh_begin (hash); k != kh_end (hash); ++k) {
      if (!kh_exist (hash, k))
        continue;
      key = kh_key (hash, k);
      val = kh_val (hash, k);
      tpl_pack (tn, 2);
    }
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}

/* Given a database filename, restore a uint32_t key, uint64_t value back to
 * the storage */
static int
restore_iu64 (GSMetric metric, const char *path, int module) {
  khash_t (iu64) * hash = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(uU))";
  int date = 0, ret = 0;
  uint32_t key;
  uint64_t val;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, metric)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      ins_iu64 (hash, key, val);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a hash and a filename, persist to disk a uint32_t key, uint64_t value */
static int
persist_iu64 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (iu64) * hash = NULL;
  tpl_node *tn = NULL;
  int date = 0;
  char fmt[] = "A(iA(uU))";
  uint32_t key;
  uint64_t val;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, metric)))
      return -1;
    kh_foreach (hash, key, val, { tpl_pack (tn, 2); });
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}

/* Given a database filename, restore a string key, uint64_t value back to
 * the storage */
static int
restore_su64 (GSMetric metric, const char *path, int module) {
  khash_t (su64) * hash = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(sU))";
  int date = 0, ret = 0;
  char *key = NULL;
  uint64_t val;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, metric)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      ins_su64 (hash, key, val);
      free (key);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a hash and a filename, persist to disk a string key, uint64_t value */
static int
persist_su64 (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (su64) * hash = NULL;
  tpl_node *tn = NULL;
  int date = 0;
  char fmt[] = "A(iA(sU))";
  const char *key = NULL;
  uint64_t val;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, metric)))
      return -1;
    kh_foreach (hash, key, val, { tpl_pack (tn, 2); });
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}

/* Given a database filename, restore a uint32_t key, GSLList value back to the
 * storage */
static int
restore_igsl (GSMetric metric, const char *path, int module) {
  khash_t (igsl) * hash = NULL;
  tpl_node *tn;
  char fmt[] = "A(iA(uu))";
  int date = 0, ret = 0;
  uint32_t key, val;

  if (!(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  tpl_load (tn, TPL_FILE, path);
  while (tpl_unpack (tn, 1) > 0) {
    if ((ret = insert_restored_date (date)) == 2)
      continue;
    if (ret == -1 || !(hash = get_hash (module, date, metric)))
      break;

    while (tpl_unpack (tn, 2) > 0) {
      ins_igsl (hash, key, val);
    }
  }
  tpl_free (tn);

  return 0;
}

/* Given a hash and a filename, persist to disk a uint32_t key, GSLList value */
static int
persist_igsl (GSMetric metric, const char *path, int module) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (igkh) * dates = get_hdb (db, MTRC_DATES);
  khash_t (igsl) * hash = NULL;
  GSLList *node;
  tpl_node *tn = NULL;
  int date = 0;
  char fmt[] = "A(iA(uu))";
  uint32_t key, val;

  if (!dates || !(tn = tpl_map (fmt, &date, &key, &val)))
    return 1;

  /* *INDENT-OFF* */
  HT_FOREACH_KEY (dates, date, {
    if (!(hash = get_hash (module, date, metric)))
      return -1;
    kh_foreach (hash, key, node, {
      /* Restore prepends each agent, so write longer lists in reverse. */
      GSLList *copy = node && node->next ? list_copy (node) : NULL;
      if (copy)
        node = copy;
      while (node) {
        val = (*(uint32_t *) node->data);
        tpl_pack (tn, 2);
        node = node->next;
      }
      list_remove_nodes (copy);
    });
    tpl_pack (tn, 1);
  });
  /* *INDENT-ON* */
  close_tpl (tn, path);

  return 0;
}

/* Entry function to restore hash data by type */
static void
restore_by_type (GKHashMetric mtrc, const char *fn, int module) {
  char *path = NULL;

  if (!(path = check_restore_path (fn)))
    goto clean;

  switch (mtrc.type) {
  case MTRC_TYPE_SI32:
    restore_si32 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_IS32:
    restore_is32 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_II32:
    restore_ii32 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_U648:
    restore_u648 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_U6432:
    restore_u6432 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_IU64:
    restore_iu64 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_SU64:
    restore_su64 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_IGSL:
    restore_igsl (mtrc.metric.storem, path, module);
    break;
  default:
    break;
  }
clean:
  free (path);
}

/* Entry function to restore hash data by metric type */
static void
restore_metric_type (GModule module, GKHashMetric mtrc) {
  char *fn = NULL;

  /* the merged metrics table is backed by multiple legacy files */
  if (mtrc.type == MTRC_TYPE_IMTV) {
    restore_imtv (module);
    return;
  }

  fn = get_filename (module, mtrc);
  restore_by_type (mtrc, fn, module);
  free (fn);
}

/* Migrate legacy v1 method/protocol databases into the merged metrics
 * table.
 *
 * On success, the number of migrated databases is returned.
 * On failure or nothing to migrate, 0 is returned. */
static int
migrate_imtv (GModule module) {
  static const GSMetric metrics[] = { MTRC_METHODS, MTRC_PROTOCOLS };
  const char *modstr = NULL, *mtrstr = NULL;
  char *fn = NULL, *path = NULL;
  size_t i = 0;
  int ret = 0;

  if (!(modstr = get_module_str (module)))
    FATAL ("Unable to allocate module name.");

  for (i = 0; i < ARRAY_SIZE (metrics); ++i) {
    if (!(mtrstr = get_mtr_str (metrics[i])))
      FATAL ("Unable to allocate metric name.");

    fn = build_filename ("IS32", modstr, mtrstr);
    path = check_restore_path (fn);
    free (fn);
    if (!path)
      continue;

    if (migrate_is32_to_ii08 (metrics[i], path, module) == 0) {
      defer_migrated_unlink (path);
      ret++;
    }
    free (path);
  }

  return ret;
}

/* Migrate legacy databases for the given metric into the current storage
 * format. Consumed legacy files are queued for removal but kept on disk
 * until the migrated data has been persisted.
 *
 * Sets skip_restore when the migration replaces the regular restore for
 * this metric.
 * Returns the number of migrated databases. */
static int
migrate_metric (GModule module, GKHashMetric mtrc, int *skip_restore) {
  uint32_t dbver = get_db_version ();
  int ret = 0;
  char *fn = NULL, *path = NULL;
  const char *modstr;

  *skip_restore = 0;
  /* db is up-to-date, thus no need to migrate anything */
  if (dbver == DB_VERSION)
    return 0;

  switch (mtrc.metric.storem) {
  case MTRC_UNIQUE_KEYS:
    if (!(path = check_restore_path ("SI32_UNIQUE_KEYS.db")))
      break;
    if (migrate_unique_keys (path, dbver) != 0)
      break;
    /* the migration loaded the fingerprint table directly; skip the regular
     * restore for it */
    *skip_restore = 1;
    defer_migrated_unlink (path);
    ret++;
    break;
  case MTRC_KEYMAP:
    if (dbver >= 2)
      break;
    if (!(modstr = get_module_str (module)))
      FATAL ("Unable to allocate module name.");
    fn = build_filename ("SI32", modstr, "MTRC_KEYMAP");
    if (!(path = check_restore_path (fn)))
      break;
    if (migrate_si32_to_ii32 (mtrc.metric.storem, path, module) != 0)
      break;
    defer_migrated_unlink (path);
    ret++;
    break;
  case MTRC_METRICS:
    if (dbver >= 2)
      break;
    ret = migrate_imtv (module);
    break;
  case MTRC_AGENT_KEYS:
    if (dbver >= 2)
      break;
    if (!(path = check_restore_path ("SI32_AGENT_KEYS.db")))
      break;
    if (migrate_si32_to_ii32 (mtrc.metric.storem, path, -1) != 0)
      break;
    defer_migrated_unlink (path);
    ret++;
    break;
  case MTRC_UNIQMAP:
    if (dbver < 2)
      break;
    if (!(modstr = get_module_str (module)))
      FATAL ("Unable to allocate module name.");
    fn = build_filename ("U648", modstr, "MTRC_UNIQMAP");
    if (!(path = check_restore_path (fn)))
      break;

    /* the legacy file uses the normalized pair encoding either way; never
     * restore it directly */
    *skip_restore = 1;
    if (module == VISITORS) {
      if (migrate_visitors_uniqmap (path) != 0)
        break;
      /* the file name is only retired when the panel counts visitors off
       * the visitor key; under an hour/minute date specificity the persist
       * rewrites it in place */
      if (module_vkey_data (VISITORS))
        defer_migrated_unlink (path);
      ret++;
      break;
    }
    if (module_vkey_data (module)) {
      /* visitor counting for this module now keys off the visitor key; its
       * legacy uniqmap is dropped */
      defer_migrated_unlink (path);
      ret++;
      break;
    }
    /* the file name is reused by the current format; the migration persist
     * rewrites it in place, so it must not be queued for deletion */
    if (migrate_uniqmap (module, path) != 0)
      break;
    ret++;
    break;
  default:
    break;
  }

  free (fn);
  free (path);

  return ret;
}

static void
persist_by_type (GKHashMetric mtrc, const char *fn, int module) {
  char *path = NULL;
  int ret = 0;
  path = set_db_path (fn);

  switch (mtrc.type) {
  case MTRC_TYPE_SI32:
    ret = persist_si32 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_IS32:
    ret = persist_is32 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_II32:
    ret = persist_ii32 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_U648:
    ret = persist_u648 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_U6432:
    ret = persist_u6432 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_IU64:
    ret = persist_iu64 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_SU64:
    ret = persist_su64 (mtrc.metric.storem, path, module);
    break;
  case MTRC_TYPE_IGSL:
    ret = persist_igsl (mtrc.metric.storem, path, module);
    break;
  default:
    break;
  }

  if (ret != 0)
    persist_error = 1;
  free (path);
}

static void
persist_metric_type (GModule module, GKHashMetric mtrc) {
  char *fn = NULL;

  /* the merged metrics table is backed by multiple legacy files */
  if (mtrc.type == MTRC_TYPE_IMTV) {
    persist_imtv (module);
    return;
  }

  fn = get_filename (module, mtrc);
  persist_by_type (mtrc, fn, module);
  free (fn);
}

/* Given all the dates that we have processed, persist to disk a copy of them. */
static void
persist_dates (void) {
  tpl_node *tn;
  char *path = NULL;
  uint32_t *dates = NULL, len = 0, i, date = 0;
  char fmt[] = "A(u)";

  if (!(path = set_db_path ("I32_DATES.db")))
    return;

  dates = get_sorted_dates (&len);

  tn = tpl_map (fmt, &date);
  for (i = 0; i < len; ++i) {
    date = dates[i];
    tpl_pack (tn, 1);
  }
  close_tpl (tn, path);

  free (path);
  free (dates);
}

/* Restore all the processed dates from our last dataset */
static void
restore_dates (void) {
  tpl_node *tn;
  char *path = NULL;
  uint32_t date, idx = 0;
  char fmt[] = "A(u)";
  int len;

  if (!(path = check_restore_path ("I32_DATES.db")))
    return;

  tn = tpl_map (fmt, &date);
  tpl_load (tn, TPL_FILE, path);

  len = tpl_Alen (tn, 1);
  if (len < 0)
    return;
  persisted_dates_len = len;
  persisted_dates = xcalloc (persisted_dates_len, sizeof (uint32_t));
  while (tpl_unpack (tn, 1) > 0)
    persisted_dates[idx++] = date;

  qsort (persisted_dates, idx, sizeof (uint32_t), cmp_ui32_desc);
  tpl_free (tn);
  free (path);
}

/* Restore the database properties before loading the persisted dataset.
 *
 * If the properties database is found, non-zero is returned.
 * If it is absent, 0 is returned. */
static int
restore_db_props (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * db_props = get_hdb (db, MTRC_DB_PROPS);
  char *path = NULL;

  if (!(path = check_restore_path ("SI32_DB_PROPS.db")))
    return 0;

  restore_global_si32 (db_props, path);
  free (path);

  return 1;
}

/* Check whether the database path contains persisted panel data.
 *
 * If persisted data is found, non-zero is returned.
 * If the database path is empty, 0 is returned. */
static int
has_persisted_data (void) {
  char *path = NULL;

  if (!(path = check_restore_path ("I32_DATES.db")))
    return 0;

  free (path);
  return 1;
}

/* Load and validate persistence metadata before output initialization. */
void
preflight_persisted_data (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) *props = get_hdb (db, MTRC_DB_PROPS);
  uint32_t version = 0, level = 0, key_hi = 0, key_lo = 0;

  if (!restore_db_props () && !has_persisted_data ()) {
    init_anonymization (0, 0, 0);
    return;
  }

  if (get_db_prop (props, DB_PROP_ANONYMIZE_VERSION, &version) &&
      (!version || !get_db_prop (props, DB_PROP_ANONYMIZE_LEVEL, &level) ||
       !get_db_prop (props, DB_PROP_ANONYMIZE_KEY_HI, &key_hi) ||
       !get_db_prop (props, DB_PROP_ANONYMIZE_KEY_LO, &key_lo)))
    FATAL ("Incomplete persisted IP anonymization settings.");
  init_anonymization (version, level, u64encode (key_hi, key_lo));

  validate_request_grouping ();
}

/* Entry function to restore a global hashes */
static void
restore_global (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * overall = get_hdb (db, MTRC_CNT_OVERALL);
  khash_t (si32) * seqs = get_hdb (db, MTRC_SEQS);
  khash_t (iglp) * last_parse = get_hdb (db, MTRC_LAST_PARSE);
  khash_t (si08) * meth_proto = get_hdb (db, MTRC_METH_PROTO);

  char *path = NULL;

  restore_dates ();
  if ((path = check_restore_path ("SI32_CNT_OVERALL.db"))) {
    restore_global_si32 (overall, path);
    free (path);
  }
  if ((path = check_restore_path ("SI32_SEQS.db"))) {
    restore_global_si32 (seqs, path);
    free (path);
  }
  if ((path = check_restore_path ("SI08_METH_PROTO.db"))) {
    restore_global_si08 (meth_proto, path);
    free (path);
  }
  if ((path = check_restore_path ("IGLP_LAST_PARSE.db"))) {
    load_last_parse (last_parse, path);
    free (path);
  }
  if ((path = check_restore_path ("SS32_COUNTRY_CONTINENT.db"))) {
    restore_global_ss32 (get_hdb (db, MTRC_COUNTRY_CONTINENT), path);
    free (path);
  }
}

static void
persist_global (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * overall = get_hdb (db, MTRC_CNT_OVERALL);
  khash_t (si32) * seqs = get_hdb (db, MTRC_SEQS);
  khash_t (iglp) * last_parse = get_hdb (db, MTRC_LAST_PARSE);
  khash_t (si08) * meth_proto = get_hdb (db, MTRC_METH_PROTO);
  char *path = NULL;

  persist_dates ();
  if ((path = set_db_path ("SI32_CNT_OVERALL.db"))) {
    persist_global_si32 (overall, path);
    free (path);
  }
  if ((path = set_db_path ("SI32_SEQS.db"))) {
    persist_global_si32 (seqs, path);
    free (path);
  }
  if ((path = set_db_path ("IGLP_LAST_PARSE.db"))) {
    close_tpl (pack_last_parse (last_parse), path);
    free (path);
  }
  if ((path = set_db_path ("SI08_METH_PROTO.db"))) {
    persist_global_si08 (meth_proto, path);
    free (path);
  }
  if ((path = set_db_path ("SS32_COUNTRY_CONTINENT.db"))) {
    persist_global_ss32 (get_hdb (db, MTRC_COUNTRY_CONTINENT), path);
    free (path);
  }
}

/* Persist the database properties, marking the on-disk dataset as complete
 * for the current version. Must be written only after every other database
 * write has succeeded. */
static void
persist_db_props (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  khash_t (si32) * db_props = get_hdb (db, MTRC_DB_PROPS);
  char *path = NULL;
  uint64_t key_id = 0;

  persist_request_grouping (db_props, DB_PROP_APPEND_METHOD, conf.append_method);
  persist_request_grouping (db_props, DB_PROP_APPEND_PROTOCOL, conf.append_protocol);
  set_db_prop (db_props, DB_PROP_VERSION, DB_VERSION);
  if (conf.anonymize_ip) {
    key_id = anonymization_key_id ();
    set_db_prop (db_props, DB_PROP_ANONYMIZE_VERSION, db->anonymize.version);
    set_db_prop (db_props, DB_PROP_ANONYMIZE_LEVEL, conf.anonymize_level);
    set_db_prop (db_props, DB_PROP_ANONYMIZE_KEY_HI, key_id >> 32);
    set_db_prop (db_props, DB_PROP_ANONYMIZE_KEY_LO, (uint32_t) key_id);
  }
#ifdef HAVE_GEOLOCATION
  /* Do not bless older GEO files when that module was ignored and never loaded. */
  if (ht_module_is_initialized (GEO_LOCATION))
    set_db_prop (db_props, DB_PROP_GEO_KEY_VERSION, GEO_KEY_VERSION);
#endif

  if ((path = set_db_path ("SI32_DB_PROPS.db"))) {
    persist_global_si32 (db_props, path);
    free (path);
  }
}

/* Retire original IP tables only after saving the converted dataset. */
static void
retire_unmasked_databases (void) {
  char *dirpath = NULL, *path = NULL;
  DIR *dir = NULL;
  struct dirent *entry = NULL;

  if (!conf.anonymize_ip)
    return;

  dirpath = build_db_path ("", 0);
  if (!(dir = opendir (dirpath)))
    FATAL ("Unable to retire unmasked databases in '%s': %s", dirpath, strerror (errno));

  while ((entry = readdir (dir))) {
    if (!is_anonymized_database (entry->d_name))
      continue;
    path = build_db_path (entry->d_name, 0);
    if (unlink (path) != 0 && errno != ENOENT)
      FATAL ("Unable to remove unmasked database '%s': %s", path, strerror (errno));
    free (path);
  }
  closedir (dir);
  free (dirpath);
}

/* Persist the bounded numeric activity ring independently of visitor identities. */
static void
persist_comparison (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  const GComparisonStore *store = &db->comparison;
  GComparisonBucket bucket = { 0 };
  uint64_t first = store->first, last = store->last;
  char *path = set_db_path (COMPARISON_STORE_FILE);
  char fmt[] = "UUA(UUUUUU)";
  tpl_node *tn = tpl_map (fmt, &first, &last, &bucket.stamp,
                         &bucket.values[COMPARISON_REQUESTS], &bucket.values[COMPARISON_BANDWIDTH],
                         &bucket.values[COMPARISON_STATIC], &bucket.values[COMPARISON_ERRORS],
                         &bucket.values[COMPARISON_ANALYZED]);
  size_t i = 0;

  if (!tn)
    FATAL ("Unable to allocate comparison persistence data.");

  for (i = 0; i < store->capacity; i++) {
    bucket = store->buckets[i];
    if (!bucket.stamp || bucket.stamp > last ||
        last / COMPARISON_DAY_BUCKETS - bucket.stamp / COMPARISON_DAY_BUCKETS >= comparison_history_days ())
      continue;

    tpl_pack (tn, 1);
  }

  tpl_pack (tn, 0);
  close_tpl (tn, path);
  free (path);
}

/* Restore the retained numeric comparison history. */
static void
restore_comparison (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  GComparisonStore *store = &db->comparison;
  GComparisonBucket bucket = { 0 };
  uint64_t first = 0, last = 0;
  char *path = check_restore_path (COMPARISON_STORE_FILE);
  char fmt[] = "UUA(UUUUUU)";
  tpl_node *tn = NULL;
  size_t count = 0;

  if (!path || !conf.compare_max_window) {
    free (path);
    return;
  }

  tn = tpl_map (fmt, &first, &last, &bucket.stamp,
                &bucket.values[COMPARISON_REQUESTS], &bucket.values[COMPARISON_BANDWIDTH],
                &bucket.values[COMPARISON_STATIC], &bucket.values[COMPARISON_ERRORS],
                &bucket.values[COMPARISON_ANALYZED]);
  if (!tn || tpl_load (tn, TPL_FILE, path) != 0 || tpl_unpack (tn, 0) <= 0 || first > last ||
      (last && !comparison_bucket_date (last)))
    FATAL ("Invalid comparison history: %s", path);

  store->first = first;
  store->last = last;
  comparison_init_store (store);
  while (tpl_unpack (tn, 1) > 0) {
    if (++count > COMPARISON_MAX_HISTORY_DAYS * COMPARISON_DAY_BUCKETS || !bucket.stamp ||
        bucket.stamp < first || bucket.stamp > last ||
        last / COMPARISON_DAY_BUCKETS - bucket.stamp / COMPARISON_DAY_BUCKETS >= COMPARISON_MAX_HISTORY_DAYS)
      FATAL ("Invalid comparison bucket: %s", path);

    if (last / COMPARISON_DAY_BUCKETS - bucket.stamp / COMPARISON_DAY_BUCKETS >= comparison_history_days ())
      continue;
    if (store->buckets[bucket.stamp % store->capacity].stamp)
      FATAL ("Duplicate comparison bucket: %s", path);

    store->buckets[bucket.stamp % store->capacity] = bucket;
  }

  tpl_free (tn);
  free (path);
}

/* Save the dataset and publish its metadata after all table writes succeed. */
void
persist_data (void) {
  GModule module;
  int i, n = 0;
  char *path = NULL;
  tpl_node *recent = NULL;

  persist_error = 0;
  persist_anonymization_key ();
  persist_global ();
  persist_comparison ();

  path = set_db_path (COMPARISON_RECENT_FILE);
  if (!(recent = comparison_recent_pack ()))
    FATAL ("Unable to pack recent distinct history: %s", path);
  close_tpl (recent, path);
  free (path);

  n = global_metrics_len;
  for (i = 0; i < n; ++i)
    persist_by_type (global_metrics[i], global_metrics[i].filename, -1);

  n = module_metrics_len;
  /* Hidden empty panels still own storage that must be written to retire
   * discarded legacy rows, including when new dates were parsed. */
  for (module = 0; module < TOTAL_MODULES; ++module) {
    if (!ht_module_is_initialized (module))
      continue;
    for (i = 0; i < n; ++i) {
      persist_metric_type (module, module_metrics[i]);
    }
  }

  /* the version metadata is written last so an interrupted or failed persist
   * never marks an incomplete dataset as current */
  if (persist_error == 0) {
    persist_db_props ();
    if (persist_error == 0)
      retire_unmasked_databases ();
  } else {
    LOG_DEBUG (("Failed to write one or more database files; version metadata withheld\n"));
  }
}

/* Entry function to restore hashes */
void
restore_data (void) {
  GKDB *db = get_db_instance (DB_INSTANCE);
  int migrated = 0, skip = 0;
  int privacy_migration = 0;
  GModule module;
  int i, n = 0;
  char *path = NULL;

  restore_global ();
  restore_comparison ();

  path = check_restore_path (COMPARISON_RECENT_FILE);
  if (path && conf.compare_max_window && !comparison_recent_restore (path))
    FATAL ("Invalid recent distinct history: %s", path);
  free (path);

  n = global_metrics_len;
  for (i = 0; i < n; ++i) {
    migrated += migrate_metric (-1, global_metrics[i], &skip);
    if (!skip)
      restore_by_type (global_metrics[i], global_metrics[i].filename, -1);
  }

  n = module_metrics_len;
  for (module = 0; module < TOTAL_MODULES; ++module) {
    if (!ht_module_is_initialized (module))
      continue;
    for (i = 0; i < n; ++i) {
      migrated += migrate_metric (module, module_metrics[i], &skip);
      if (!skip)
        restore_metric_type (module, module_metrics[i]);
    }
  }

#ifdef HAVE_GEOLOCATION
  restore_geo_key_format ();
#endif

  comparison_restore_counters ();
  anonymize_restored_hosts ();

  privacy_migration = conf.anonymize_ip && !db->anonymize.restored_level &&
    (conf.persist || migrated) && has_persisted_data ();
  if (migrated || privacy_migration) {
    /* persist the migrated data in the current format before removing the
     * legacy files, so an interrupted or failed migration simply runs
     * again */
    persist_data ();
    /* Commit the identity conversion before accepting new log records. A
     * failed conversion must not advance resume markers past unsaved IDs. */
    if (privacy_migration && persist_error)
      FATAL ("Unable to save IP anonymization conversion; fix the database write error and retry.");
    if (persist_error == 0)
      unlink_migrated_files ();
    if (privacy_migration)
      db->anonymize.restored_level = conf.anonymize_level;
    if (!conf.persist)
      conf.persist = 1;
  }

}

void
free_persisted_data (void) {
  free (persisted_dates);
}
