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

#ifndef PARSER_H_INCLUDED
#define PARSER_H_INCLUDED

#define KEY_FOUND       1
#define KEY_NOT_FOUND  -1
#define LINE_BUFFER     4096 /* read at most this num of chars */
#define NUM_TESTS       20 /* test this many lines from the log */
#define MAX_LOG_ERRORS  20
#define READ_BYTES      4096u
#define MAX_BATCH_LINES 8192u /* max number of lines to read per batch before a reflow */
#define MAX_MIME_OUT    256

/* Comments and empty lines do not occupy a record position on restore. */
#define PARSE_LINE_IGNORED -1

#define LINE_LEN          23
#define ERROR_LEN        255
#define REF_SITE_LEN     511 /* maximum length of a referring site */
#define CACHE_STATUS_LEN   7

#define ERR_SPEC_TOKN_NUL          0x1
#define ERR_SPEC_TOKN_INV          0x2
#define ERR_SPEC_SFMT_MIS          0x3
#define ERR_SPEC_LINE_INV          0x4
#define ERR_LOG_NOT_FOUND          0x5
#define ERR_LOG_REALLOC_FAILURE    0x6
#define ERR_SPEC_VHOST_PORT        0x7


#include <stdio.h>
#include <stdatomic.h>
#include <pthread.h>

#include "commons.h"
#include "gslist.h"
#include "fileio.h"
#include "sha256.h"
#include "utm.h"

typedef struct GLogProp_ {
  char *filename;               /* filename including path */
  char *fname;                  /* basename(filename) */
  uint64_t inode;               /* inode of the log */
  uint64_t size;                /* original size of log */
} GLogProp;

/* Log properties. Note: This is per line parsed */
typedef struct GLogItem_ {
  char *agent;
  char *browser;
  char *browser_type;
  char *continent;
  char *country;
  char *city;
  char *asn;
  char *date;
  char *host;
  char *method;
  char *os;
  char *os_type;
  char *protocol;
  char *qstr;
  char *ref;
  char *req;
  char *req_key;
  int status;
  char *time;
  uint64_t uniq_key;
  char *vhost;
  char *userid;
  char *cache_status;
  char *utm_path;

  GUTM utm;

  char site[REF_SITE_LEN + 1];

  uint64_t resp_size;
  uint64_t serve_time;

  uint32_t asn_number;
  uint32_t numdate;
  uint32_t line_num;
  uint32_t agent_hash;
  int asn_resolved;             /* 0: not run, 1: not found, 2: found. */
  int ignorelevel;
  int type_ip;
  int is_404;
  int is_static;
  int uniq_nkey;
  int uniq_first;
  int agent_nkey;

  /* UMS */
  char *mime_type;
  char *tls_type;
  char *tls_cypher;
  char *tls_type_cypher;
  char *tls_type_cypher_group;
  char *tls_group;
  const char *tls_cipher_version;       /* static name of the protocol a numeric cipher implies */

  char *errstr;
  struct tm dt;
} GLogItem;

typedef struct GLastParse_ {
  uint32_t line;
  int64_t ts;
  uint64_t size;
  uint16_t snippetlen;
  uint8_t fingerprint[SHA256_DIGEST_SIZE];
  /* Not saved to disk. A log may grow while it is read, so length can be past
   * size, which is taken before the first read. */
  uint64_t length;              /* bytes read */
  uint64_t tail;                /* hash of the last bytes before length */
} GLastParse;

/* Overall parsed log properties */
typedef struct GLog_ {
  uint8_t piping:1;
  uint8_t resumed:1;            /* continued a log renamed to this name */
  _Atomic uint8_t log_erridx;
  _Atomic uint32_t read;        /* records read, including invalid records */
  uint64_t bytes;               /* bytes read on each iteration */
  uint64_t length;              /* length read from the log so far */
  _Atomic uint64_t invalid;     /* invalid lines for this log */
  uint64_t processed;           /* lines proceeded for this log */

  uint16_t snippetlen;
  char snippet[READ_BYTES + 1];
  /* A prior run may have fingerprinted a shorter prefix before the file grew. */
  uint16_t restore_snippetlen;
  uint8_t restore_fingerprint[SHA256_DIGEST_SIZE];
  GLastParse lp;
  GLogProp props;
  struct tm start_time;
  char *fname_as_vhost;
  char **errors;
  GFileHandle *pipe;            /* piped stdin, kept open across reads */
  pthread_mutex_t error_mutex;  // Add mutex for error array
} GLog;

/* Container for all logs */
typedef struct Logs_ {
  uint8_t restored:1;
  uint8_t load_from_disk_only:1;
  uint64_t *processed;
  uint64_t offset;
  int size;                     /* num items */
  int idx;
  char *filename;
  GLog *glog;
} Logs;

/* Pthread jobs for multi-thread */
typedef struct GJob_ {
  _Atomic uint32_t cnt;         // Make atomic
  uint32_t line_num;            /* next record in file order, zero based */
  int p, test, dry_run, running;
  GLog *glog;
  GLogItem **logitems;
  char **lines;
} GJob;

/* Raw data field type */
typedef enum {
  U32,
  STR
} datatype;

/* Raw Data extracted from table stores */
typedef struct GRawDataItem_ {
  uint32_t nkey;
  union {
    const char *data;
    uint32_t hits;
  };
} GRawDataItem;

/* Raw Data per module */
typedef struct GRawData_ {
  GRawDataItem *items;          /* data */
  GModule module;               /* current module */
  datatype type;
  int idx;                      /* first level index */
  int size;                     /* total num of items on ht */
  int capacity;                 /* max items retained from the ht */
} GRawData;


char *extract_by_delim (const char **str, const char *end);
char **test_format (Logs * logs, int *len);
GFileRead gfile_getline (GFileHandle * fh, char **out);
int is_likely_same_log (GLog * glog, const GLastParse * lp);
int parse_line (GLog * glog, char *line, uint32_t line_num, int dry_run, GLogItem ** logitem_out);
int parse_log (Logs * logs, int dry_run);
int set_glog (Logs * logs, const char *filename);
int set_initial_persisted_data (GLog * glog, GFileHandle * fh, const char *fn);
int set_log (Logs * logs, const char *value);
uint64_t hash_log_tail (GFileHandle * fh, uint64_t size);
void free_glog (GLogItem * logitem);
void free_logerrors (GLog * glog);
void free_logs (Logs * logs);
void free_raw_data (GRawData * raw_data);
void output_logerrors (void);
void *process_lines_thread (void *arg);
void reset_struct (Logs * logs);

GLogItem *init_log_item (GLog * glog);
GRawDataItem *new_grawdata_item (unsigned int size);
GRawData *new_grawdata (void);
Logs *init_logs (int size);
Logs *new_logs (int size);

#endif
