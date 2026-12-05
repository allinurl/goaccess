/**
 * fileio.c -- gFile I/O abstraction layer for goaccess
 * This provides a unified interface for reading both regular and gzipped files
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "fileio.h"

#ifdef HAVE_ZLIB
/* Check if a file is gzipped by examining its magic bytes */
static int
is_gzipped_file (const char *filename) {
  FILE *fp;
  unsigned char magic[2];
  int result = 0;

  if ((fp = fopen (filename, "rb")) == NULL)
    return 0;

  if (fread (magic, 1, 2, fp) == 2) {
    /* gzip magic number is 0x1f 0x8b */
    if (magic[0] == 0x1f && magic[1] == 0x8b)
      result = 1;
  }

  fclose (fp);
  return result;
}
#endif

/* Open a file for reading, automatically detecting gzip compression */
GFileHandle *
gfile_open (const char *filename, const char *mode) {
  GFileHandle *fh;

  if ((fh = calloc (1, sizeof (GFileHandle))) == NULL)
    return NULL;

#ifdef HAVE_ZLIB
  /* Check if file is gzipped */
  if (is_gzipped_file (filename)) {
    fh->is_gzipped = 1;
    fh->gzfp = gzopen (filename, mode);
    if (fh->gzfp == NULL) {
      free (fh);
      return NULL;
    }
    fh->fp = NULL;
    return fh;
  }
#endif

  /* Open as regular file */
#ifdef HAVE_ZLIB
  fh->is_gzipped = 0;
  fh->gzfp = NULL;
#endif
  fh->fp = fopen (filename, mode);
  if (fh->fp == NULL) {
    free (fh);
    return NULL;
  }

  return fh;
}

/* Close a file handle */
void
gfile_close (GFileHandle *fh) {
  if (!fh)
    return;

#ifdef HAVE_ZLIB
  if (fh->is_gzipped && fh->gzfp) {
    gzclose (fh->gzfp);
  } else
#endif
  if (fh->fp) {
    fclose (fh->fp);
  }

  free (fh);
}

/* Check for file errors */
int
gfile_error (GFileHandle *fh) {
  if (!fh)
    return 1;

#ifdef HAVE_ZLIB
  if (fh->is_gzipped && fh->gzfp) {
    int errnum;
    gzerror (fh->gzfp, &errnum);
    return errnum != Z_OK && errnum != Z_STREAM_END;
  }
#endif

  if (fh->fp)
    return ferror (fh->fp);

  return 1;
}

/* Classify a stream read that returned no data.
 *
 * At the end of input, GFILE_READ_EOF is returned.
 * Otherwise, the status matching the errno of the read is returned. */
static GFileRead
stream_read_status (GFileHandle *fh) {
  /* A non-blocking stream keeps its error indicator once it has reported
   * EAGAIN, so only the end-of-file indicator and the errno of this very read
   * tell the outcomes apart. */
  if (feof (fh->fp))
    return GFILE_READ_EOF;

  fh->read_errno = errno;
  if (errno == EAGAIN || errno == EWOULDBLOCK)
    return GFILE_READ_AGAIN;
  if (errno == EINTR)
    return GFILE_READ_INTR;

  return GFILE_READ_ERROR;
}

/* Read a line from the file and report why when there is none.
 *
 * On success, GFILE_READ_OK is returned and buf holds the data read.
 * On failure, the status describing why nothing was read is returned. */
GFileRead
gfile_gets (char *buf, int size, GFileHandle *fh) {
  if (!fh || !buf || size <= 0)
    return GFILE_READ_ERROR;

#ifdef HAVE_ZLIB
  if (fh->is_gzipped && fh->gzfp) {
    if (gzgets (fh->gzfp, buf, size))
      return GFILE_READ_OK;
    /* gzgets() comes back empty for a damaged archive as it does at its end */
    return gfile_error (fh) ? GFILE_READ_ERROR : GFILE_READ_EOF;
  }
#endif

  if (!fh->fp)
    return GFILE_READ_ERROR;

  /* the C library never clears errno, so a stale value would be misread */
  errno = 0;
  if (fgets (buf, size, fh->fp))
    return GFILE_READ_OK;

  return stream_read_status (fh);
}

/* Check if end of file is reached */
int
gfile_eof (GFileHandle *fh) {
  if (!fh)
    return 1;

#ifdef HAVE_ZLIB
  if (fh->is_gzipped && fh->gzfp) {
    return gzeof (fh->gzfp);
  }
#endif

  if (fh->fp)
    return feof (fh->fp);

  return 1;
}

/* Read data from file */
int
gfile_read (void *buf, size_t size, size_t count, GFileHandle *fh) {
  if (!fh || !buf)
    return 0;

#ifdef HAVE_ZLIB
  if (fh->is_gzipped && fh->gzfp) {
    int bytes_to_read = size * count;
    int bytes_read = gzread (fh->gzfp, buf, bytes_to_read);
    if (bytes_read < 0)
      return 0;
    return bytes_read / size;
  }
#endif

  if (fh->fp)
    return fread (buf, size, count, fh->fp);

  return 0;
}

/* Seek to a position in the file.
 *
 * On success, 0 is returned.
 * On failure, non-zero is returned. */
int
gfile_seek (GFileHandle *fh, off_t offset, int whence) {
  if (!fh)
    return -1;

#ifdef HAVE_ZLIB
  if (fh->is_gzipped && fh->gzfp)
    return (gzseek (fh->gzfp, offset, whence) == -1) ? -1 : 0;
#endif

  if (fh->fp)
    return fseeko (fh->fp, offset, whence);

  return -1;
}

/* Get the current position in the file.
 *
 * On success, the current offset is returned.
 * On failure, -1 is returned. */
off_t
gfile_tell (GFileHandle *fh) {
  if (!fh)
    return -1;

#ifdef HAVE_ZLIB
  if (fh->is_gzipped && fh->gzfp) {
    return gztell (fh->gzfp);
  }
#endif

  if (fh->fp)
    return ftello (fh->fp);

  return -1;
}

/* Describe the failure behind a GFILE_READ_ERROR.
 *
 * On success, a message describing the failed read is returned.
 * Without a usable handle, a generic message is returned. */
const char *
gfile_strerror (GFileHandle *fh) {
#ifdef HAVE_ZLIB
  int errnum = Z_OK;
#endif

  if (!fh)
    return "Invalid file handle";

#ifdef HAVE_ZLIB
  if (fh->is_gzipped && fh->gzfp)
    return gzerror (fh->gzfp, &errnum);
#endif

  return strerror (fh->read_errno);
}
