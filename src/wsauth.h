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

#ifndef WSAUTH_H_INCLUDED
#define WSAUTH_H_INCLUDED

#include <time.h>

/* Shortest accepted secret in bytes. RFC 7518 section 3.2 requires an HS256
 * key at least as large as the 256-bit SHA-256 output. */
#define WS_AUTH_SECRET_MIN_LEN 32
#define MAX_JWT_PAYLOAD 512
#define DEFAULT_EXPIRE_TIME 28800 // seconds

char *create_jwt_token (void);
char *generate_jwt (const char *secret, const char *payload);
char *generate_ws_auth_secret (void);
char *read_secret_from_file (const char *path);
int is_valid_ws_auth_secret (const char *secret);
int verify_jwt_token (const char *jwt, const char *secret, time_t * expires_at);

#endif // for #ifndef WSAUTH_H
