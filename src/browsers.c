/**
 * browsers.c -- functions for dealing with browsers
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

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

#include "browsers.h"

#include "error.h"
#include "settings.h"
#include "util.h"
#include "xmalloc.h"

#define BROWSER_TYPE_FEDIVERSE "Fediverse"

/* Group of the rules whose token starts with the given two bytes, the second
 * one being '\0' for a token of a single byte. Groups that collide only cost
 * extra comparisons. */
#define BROWSER_GROUPS 4096
#define BROWSER_GROUP(a, b) \
  ((((unsigned char) (a) << 5) ^ (unsigned char) (b)) & (BROWSER_GROUPS - 1))

/* Rules grouped by the first two bytes of their token, so that a user agent is
 * only compared with the rules that can start at each of its bytes. */
typedef struct GBrowserIndex_ {
  int head[BROWSER_GROUPS];     /* first rule of each group, or -1 */
  int *next;                    /* next rule of the same group, or -1 */
  int has_single;               /* whether any token is a single byte */
} GBrowserIndex;

static char ***browsers_hash = NULL;
static GBrowserIndex browsers_index;
static GBrowserIndex user_browsers_index;

static const char *const browsers[][2] = {
  /* Fediverse: known ActivityPub server user agents. */
  {"PixelFedBot", BROWSER_TYPE_FEDIVERSE},
  {"ActivityRelay", BROWSER_TYPE_FEDIVERSE},
  {"ActivityPub", BROWSER_TYPE_FEDIVERSE},
  {"Akkoma", BROWSER_TYPE_FEDIVERSE},
  {"BookWyrm", BROWSER_TYPE_FEDIVERSE},
  {"Friendica", BROWSER_TYPE_FEDIVERSE},
  {"gotosocial", BROWSER_TYPE_FEDIVERSE},
  {"HomeTown", BROWSER_TYPE_FEDIVERSE},
  {"Lemmy", BROWSER_TYPE_FEDIVERSE},
  {"Mastodon", BROWSER_TYPE_FEDIVERSE},
  {"Misskey", BROWSER_TYPE_FEDIVERSE},
  {"PeerTube", BROWSER_TYPE_FEDIVERSE},
  {"Pixelfed", BROWSER_TYPE_FEDIVERSE},
  {"Pleroma", BROWSER_TYPE_FEDIVERSE},
  {"WriteFreely", BROWSER_TYPE_FEDIVERSE},

  /* Specific signatures must precede the broader fallback tokens below. */
  {"Apache-HttpClient", "HTTP Library"},
  {"Java-http-client", "HTTP Library"},
  {"node-fetch", "HTTP Library"},
  {"GoogleHC", "Uptime"},

  /* Game Systems: place game console browsers here */
  {"Xbox One", "Game Systems"},
  {"Xbox", "Game Systems"},
  {"PlayStation", "Game Systems"},
  {"NintendoBrowser", "Game Systems"},
  {"Valve Steam", "Game Systems"},
  {"Origin", "Game Systems"},
  {"Raptr", "Game Systems"},

  /* Based on Internet Explorer: browsers based on IE engine */
  {"Avant Browser", "Others"},
  {"IEMobile", "MSIE"},
  {"MSIE", "MSIE"},
  {"Trident/7.0", "MSIE"},
  {"Edg", "Edge"},
  {"Edge", "Edge"},

  /* Surf Browser */
  {"Surf", "Surf"},

  /* Opera: place all opera-related user agents here */
  {"Opera Mini", "Opera"},
  {"Opera Mobi", "Opera"},
  {"Opera", "Opera"},
  {"OPR/", "Opera"},
  {"OPiOS", "Opera"},
  {"OPT/", "Opera"},
  {"Coast", "Opera"},

  {"FBAV", "Facebook App"},
  {"FBSV", "Facebook App"},
  {"FBAN", "Facebook App"},
  {"FB_IAB", "Facebook App"},

  /* Others: miscellaneous user agents that don't fit other categories */
  {"Homebrew", "Others"},
  {"APT-", "Others"},
  {"Apt-Cacher", "Others"},
  {"Aptly", "Others"},
  {"Chef Client", "Others"},
  {"Huawei", "Others"},
  {"HUAWEI", "Others"},
  {"BlackBerry", "Others"},
  {"BrowserX", "Others"},
  {"Dalvik", "Others"},
  {"Dillo", "Others"},
  {"ELinks", "Text-based"},
  {"Epiphany", "Others"},
  {"Firebird", "Others"},
  {"Galeon", "Others"},
  {"google-cloud-sdk", "Others"},
  {"IBrowse", "Others"},
  {"K-Meleon", "Others"},
  {"Konqueror", "Others"},
  {"Links", "Text-based"},
  {"Lynx", "Text-based"},
  {"chawan", "Text-based"},
  {"Midori", "Others"},
  {"Minefield", "Others"},
  {"Mosaic", "Others"},
  {"Netscape", "Others"},
  {"SeaMonkey", "Others"},
  {"UCBrowser", "Others"},
  {"Wget", "Others"},
  {"libfetch", "Others"},
  {"check_http", "Others"},
  {"Go-http-client", "Others"},
  {"curl", "Others"},
  {"midori", "Others"},
  {"w3m", "Text-based"},
  {"MicroMessenger", "Others"},
  {"Apache", "Others"},
  {"JOSM", "Others"},
  {"pacman", "Others"},
  {"Pamac", "Others"},
  {"libwww-perl", "Others"},
  {"python-requests", "Others"},
  {"PackageKit", "Others"},
  {"F-Droid", "Others"},
  {"okhttp", "Others"},
  {"node", "Others"},
  {"PrivacyBrowser", "Others"},
  {"Transmission", "Others"},
  {"WebDrive", "Others"},
  {"libmpv", "Others"},
  {"aria2", "Others"},
  {"Electron", "Others"},
  {"Chromium", "Chrome"},
  {"QtWebEngine", "Others"},
  {"SamsungBrowser", "Samsung Internet"},
  {"Silk/", "Silk"},
  {"MiuiBrowser", "Others"},
  {"HuaweiBrowser", "Others"},
  {"HeyTapBrowser", "Others"},
  {"VivoBrowser", "Others"},
  {"QQBrowser", "Others"},
  {"Instagram", "Others"},
  {"TikTok", "Others"},
  {"Snapchat", "Others"},
  {"Pinterest", "Others"},
  {"Roku", "Others"},
  {"Tizen", "Others"},
  {"Web0S", "Others"},

  /* Feed Readers: place all feed reader user agents here */
  {"AppleNewsBot", "Feeds"},
  {"Bloglines", "Feeds"},
  {"Digg Feed Fetcher", "Feeds"},
  {"Feedbin", "Feeds"},
  {"FeedHQ", "Feeds"},
  {"Feedly", "Feeds"},
  {"Flipboard", "Feeds"},
  {"inoreader.com", "Feeds"},
  {"Netvibes", "Feeds"},
  {"NewsBlur", "Feeds"},
  {"PinRSS", "Feeds"},
  {"theoldreader.com", "Feeds"},
  {"WordPress.com Reader", "Feeds"},
  {"YandexBlogs", "Feeds"},
  {"Brainstorm", "Feeds"},
  {"Akregator", "Feeds"},
  {"Apple-PubSub", "Feeds"},
  {"BTWebClient", "Feeds"},
  {"com apple.Safari.WebFeedParser", "Feeds"},
  {"FeedDemon", "Feeds"},
  {"Feedy", "Feeds"},
  {"Fever", "Feeds"},
  {"FreshRSS", "Feeds"},
  {"Liferea", "Feeds"},
  {"NetNewsWire", "Feeds"},
  {"RSSOwl", "Feeds"},
  {"Thunderbird", "Feeds"},
  {"Tiny Tiny RSS", "Feeds"},
  {"Winds", "Feeds"},

  /* AI Crawlers: self-identifying training, search and assistant agents. */
  {"Google-CloudVertexBot", BROWSER_TYPE_AI_CRAWLERS},
  {"Cloudflare-AI-Search", BROWSER_TYPE_AI_CRAWLERS},
  {"Claude-SearchBot", BROWSER_TYPE_AI_CRAWLERS},
  {"meta-externalfetcher", BROWSER_TYPE_AI_CRAWLERS},
  {"meta-externalagent", BROWSER_TYPE_AI_CRAWLERS},
  {"meta-webindexer", BROWSER_TYPE_AI_CRAWLERS},
  {"MistralAI-Index", BROWSER_TYPE_AI_CRAWLERS},
  {"MistralAI-User", BROWSER_TYPE_AI_CRAWLERS},
  {"Amzn-SearchBot", BROWSER_TYPE_AI_CRAWLERS},
  {"OAI-SearchBot", BROWSER_TYPE_AI_CRAWLERS},
  {"Perplexity-User", BROWSER_TYPE_AI_CRAWLERS},
  {"PerplexityBot", BROWSER_TYPE_AI_CRAWLERS},
  {"ChatGPT-User", BROWSER_TYPE_AI_CRAWLERS},
  {"DuckAssistBot", BROWSER_TYPE_AI_CRAWLERS},
  {"FacebookBot", BROWSER_TYPE_AI_CRAWLERS},
  {"Claude-User", BROWSER_TYPE_AI_CRAWLERS},
  {"ClaudeBot", BROWSER_TYPE_AI_CRAWLERS},
  {"Bytespider", BROWSER_TYPE_AI_CRAWLERS},
  {"ZipchatBot", BROWSER_TYPE_AI_CRAWLERS},
  {"slopsearch", BROWSER_TYPE_AI_CRAWLERS},
  {"bigsur.ai", BROWSER_TYPE_AI_CRAWLERS},
  {"Cotoyogi", BROWSER_TYPE_AI_CRAWLERS},
  {"Anomura", BROWSER_TYPE_AI_CRAWLERS},
  {"AI2Bot", BROWSER_TYPE_AI_CRAWLERS},
  {"YouBot", BROWSER_TYPE_AI_CRAWLERS},
  {"GPTBot", BROWSER_TYPE_AI_CRAWLERS},

  /* Crawlers: all bot and crawler user agents grouped together */
  {"OAI-AdsBot", "Crawlers"},
  {"AdsBot", "Crawlers"},
  {"AdsBot-Google", "Crawlers"},
  {"APIs-Google", "Crawlers"},
  {"AppEngine-Google", "Crawlers"},
  {"Mediapartners-Google", "Crawlers"},
  {"Google-InspectionTool", "Crawlers"},
  {"Google-Extended", "Crawlers"},
  {"GoogleOther", "Crawlers"},
  {"Google-Read-Aloud", "Crawlers"},
  {"Google", "Crawlers"},
  {"WhatsApp", "Crawlers"},
  {"Applebot-Extended", "Crawlers"},
  {"Applebot", "Crawlers"},
  {"AppleBot", "Crawlers"}, /* Retain compatibility with the legacy spelling. */
  {"facebookexternalhit", "Crawlers"},
  {"Facebot", "Crawlers"},
  {"Twitter", "Crawlers"},
  {"Twitterbot", "Crawlers"},
  {"Slackbot-LinkExpanding", "Crawlers"},
  {"Slack-ImgProxy", "Crawlers"},
  {"Slack", "Crawlers"},
  {"TelegramBot", "Crawlers"},
  {"Sogou", "Crawlers"},
  {"Java", "Crawlers"},
  {"Jakarta Commons-HttpClient", "Crawlers"},
  {"netEstate", "Crawlers"},
  {"PiplBot", "Crawlers"},
  {"Baidu", "Crawlers"},
  {"IstellaBot", "Crawlers"},
  {"heritrix", "Crawlers"},
  {"PagesInventory", "Crawlers"},
  {"rogerbot", "Crawlers"},
  {"fastbot", "Crawlers"},
  {"yacybot", "Crawlers"},
  {"PycURL", "Crawlers"},
  {"PHP", "Crawlers"},
  {"AndroidDownloadManager", "Crawlers"},
  {"Embedly", "Crawlers"},
  {"ruby", "Crawlers"},
  {"Ruby", "Crawlers"},
  {"python", "Crawlers"},
  {"Python", "Crawlers"},
  {"LinkedIn", "Crawlers"},
  {"LinkedInBot", "Crawlers"},
  {"Microsoft-WebDAV", "Crawlers"},
  {"DuckDuckBot", "Crawlers"},
  {"bingbot", "Crawlers"},
  {"PetalBot", "Crawlers"},
  {"MojeekBot", "Crawlers"},
  {"Discordbot", "Crawlers"},
  {"ZoominfoBot", "Crawlers"},
  {"Googlebot", "Crawlers"},
  {"DotBot", "Crawlers"},
  {"AhrefsBot", "Crawlers"},
  {"SemrushBot", "Crawlers"},
  {"archive.org_bot", "Crawlers"},
  {"BLEXBot", "Crawlers"},
  {"NetcraftSurveyAgent", "Crawlers"},
  {"Netcraft Web Server Survey", "Crawlers"},
  {"masscan", "Crawlers"},
  {"MJ12bot", "Crawlers"},
  {"Pandalytics", "Crawlers"},
  {"YandexBot", "Crawlers"},
  {"Nimbostratus-Bot", "Crawlers"},
  {"HTTP Banner Detection", "Crawlers"},
  {"Hakai", "Crawlers"},
  {"WinHttp_WINHTTPREQUEST5", "Crawlers"},
  {"NetSystemsResearch", "Crawlers"},
  {"Nextcloud Server Crawler", "Crawlers"},
  {"GoScraper", "Crawlers"},
  {"Googlebot-Image", "Crawlers"},
  {"ZmEu", "Crawlers"},
  {"DowntimeDetector", "Crawlers"},
  {"MauiBot", "Crawlers"},
  {"stagefright", "Crawlers"},
  {"ImagesiftBot", "Crawlers"},
  {"Amazonbot", "Crawlers"},
  {"CCBot", "Crawlers"},
  {"WordPress/", "Crawlers"},
  {"Synapse", "Crawlers"},
  {"Yahoo! Slurp", "Crawlers"},
  {"GoogleMobile", "Crawlers"},
  {"ZoteroTranslationServer", "Crawlers"},
  {"SkypeUriPreview", "Crawlers"},

  /* Based on Firefox: place all Firefox-based browsers here */
  {"Camino", "Others"},
  {"Iceweasel", "Firefox"},
  {"Waterfox", "Firefox"},
  {"PaleMoon", "Firefox"},
  {"Focus", "Firefox"},
  {"Klar", "Firefox"},
  {"Zen/", "Zen"},
  {"FxiOS", "Firefox"},
  {"Firefox", "Firefox"},

  /* Based on Chromium: place all Chromium-based browsers here, including BeakerBrowser under Others for consistency */
  {"Arc/", "Arc"},
  {"Brave", "Brave"},
  {"Vivaldi", "Vivaldi"},
  {"YaBrowser", "Yandex"},
  {"Whale/", "Whale"},
  {"DuckDuckGo/", "DuckDuckGo Browser"},

  /* Chrome: place all Chrome-related user agents here */
  {"HeadlessChrome", "Chrome"},
  {"Chrome", "Chrome"},
  {"CriOS", "Chrome"},

  /* Safari: place all Safari-related user agents here */
  {"Safari", "Safari"},

  /* HTTP Library or HTTP Server User Agents: place here */
  {"axios", "HTTP Library"}, /* NodeJS axios */
  {"lua-resty-http", "HTTP Library"}, /* Ngx luarestyhttp module */
  {"GuzzleHttp", "HTTP Library"},
  {"RestSharp", "HTTP Library"},
  {"http.rb", "HTTP Library"},

  /* Citation Services: place here */
  {"Citoid", "Citation"}, /* MediaWiki Citoid */
  {"EasyBib", "Citation"}, /* Easybib */

  /* Podcast Fetchers: place here */
  {"Downcast", "Podcasts"},
  {"gPodder", "Podcasts"},
  {"Instacast", "Podcasts"},
  {"iTunes", "Podcasts"},
  {"Miro", "Podcasts"},
  {"Pocket Casts", "Podcasts"},
  {"BashPodder", "Podcasts"},

  /* Uptime and Monitoring Clients: place here */
  {"Pingdom.com", "Uptime"},
  {"jetmon", "Uptime"},
  {"NodeUptime", "Uptime"},
  {"NewRelicPinger", "Uptime"},
  {"StatusCake", "Uptime"},
  {"internetVista", "Uptime"},
  {"Server Density Service Monitoring v2", "Uptime"},
  {"Better Uptime Bot", "Uptime"},
  {"Site24x7", "Uptime"},
  {"Uptime-Kuma", "Uptime"},
  {"UptimeRobot", "Uptime"},
  {"NewRelicSynthetics", "Uptime"},
  {"DatadogSynthetics", "Uptime"},
  {"ELB-HealthChecker", "Uptime"},
  {"kube-probe", "Uptime"},
  {"Fastly-HealthChecker", "Uptime"},
  {"Cloudflare-Healthchecks", "Uptime"},
  {"CloudFlare-AlwaysOnline", "Uptime"},

  /* Performance and Caching: place here */
  {"ShortPixel", "Performance"}, /* Image Optimization */
  {"WP Rocket", "Caching"}, /* Preloading Cache for WordPress Plugin */

  /* Security: place here */
  {"Barracuda Sentinel", "Security"}, /* Barricuda spear fishing service */
  {"ACI Site Scanner", "Security"}, /* Can't confirm specific vendor */

  /* Mozilla: catch-all for Mozilla-related user agents */
  {"Mozilla", "Others"},
  {"mozilla", "Others"}
};

/* Group the given rules by the first two bytes of their token, each group in
 * the order of the list. */
static void
index_browsers (GBrowserIndex *index, char ***list, int len) {
  int i, *head = NULL;

  for (i = 0; i < BROWSER_GROUPS; ++i)
    index->head[i] = -1;

  index->next = xmalloc (len * sizeof (*index->next));
  for (i = len - 1; i >= 0; --i) {
    head = &index->head[BROWSER_GROUP (list[i][0][0], list[i][0][1])];
    index->next[i] = *head;
    *head = i;
    if (list[i][0][1] == '\0')
      index->has_single = 1;
  }
}

/* Find the first rule of a group, listed before the given limit, whose token
 * is at the start of the string.
 *
 * If no rule matches, the limit is returned.
 * On success, the position of the rule in the list is returned. */
static int
match_group (const GBrowserIndex *index, char ***list, int group, const char *str, int limit) {
  const char *s = NULL, *token = NULL;
  int i;

  for (i = index->head[group]; i != -1 && i < limit; i = index->next[i]) {
    for (s = str, token = list[i][0]; *token && *token == *s; ++token, ++s);
    if (*token == '\0')
      return i;
  }

  return limit;
}

/* Find the first rule of the list whose token occurs in the user agent.
 *
 * If no rule matches, NULL is returned.
 * On success, the first occurrence of the token is returned and idx is set to
 * the position of the rule in the list. */
static char *
find_browser (const GBrowserIndex *index, char ***list, int len, char *str, int *idx) {
  char *match = NULL;
  int i, best = len;

  /* only a rule listed before the best one so far can replace it */
  for (; *str && best > 0; ++str) {
    i = match_group (index, list, BROWSER_GROUP (str[0], str[1]), str, best);
    if (index->has_single)
      i = match_group (index, list, BROWSER_GROUP (str[0], '\0'), str, i);
    if (i < best) {
      best = i;
      match = str;
    }
  }
  *idx = best;

  return match;
}

/* Free all browser entries from our array of key/value pairs. */
void
free_browsers_hash (void) {
  size_t i;
  int j;

  for (i = 0; i < ARRAY_SIZE (browsers); ++i) {
    free (browsers_hash[i][0]);
    free (browsers_hash[i][1]);
    free (browsers_hash[i]);
  }
  free (browsers_hash);
  free (browsers_index.next);

  for (j = 0; j < conf.browsers_hash_idx; ++j) {
    free (conf.user_browsers_hash[j][0]);
    free (conf.user_browsers_hash[j][1]);
    free (conf.user_browsers_hash[j]);
  }
  if (conf.browsers_file) {
    free (conf.user_browsers_hash);
    free (user_browsers_index.next);
  }
}

static int
is_dup (char ***list, int len, const char *browser) {
  int i;
  /* check for dups */
  for (i = 0; i < len; ++i) {
    if (strcmp (browser, list[i][0]) == 0)
      return 1;
  }
  return 0;
}

/* Set a browser/type pair into our multidimensional array of browsers.
 *
 * On duplicate functions returns void.
 * Otherwise memory is mallo'd for our array entry. */
static void
set_browser (char ***list, int idx, const char *browser, const char *type) {
  list[idx] = xcalloc (2, sizeof (char *));
  list[idx][0] = xstrdup (browser);
  list[idx][1] = xstrdup (type);
}

/* Parse the key/value pair from the browser list file. */
static void
parse_browser_token (char ***list, char *line, int n) {
  char *val;
  size_t idx = 0;

  /* key */
  idx = strcspn (line, "\t");
  if (strlen (line) == idx)
    FATAL ("Malformed browser name at line: %d", n);

  line[idx] = '\0';

  /* value */
  val = line + (idx + 1);
  idx = strspn (val, "\t");
  if (strlen (val) == idx)
    FATAL ("Malformed browser category at line: %d", n);
  val = val + idx;
  val = trim_str (val);

  if (is_dup (list, conf.browsers_hash_idx, line)) {
    LOG_INVALID (("Duplicate browser entry: %s", line));
    return;
  }

  set_browser (list, conf.browsers_hash_idx, line, val);
  conf.browsers_hash_idx++;
}

/* Parse our default array of browsers and put them on our hash including those
 * from the custom parsed browsers file.
 *
 * On error functions returns void.
 * Otherwise browser entries are put into the hash. */
void
parse_browsers_file (void) {
  char line[MAX_LINE_BROWSERS + 1];
  FILE *file;
  int n = 0;
  size_t i, len = ARRAY_SIZE (browsers);

  browsers_hash = xmalloc (ARRAY_SIZE (browsers) * sizeof (char **));
  /* load hash from the browser's array (default)  */
  for (i = 0; i < len; ++i) {
    set_browser (browsers_hash, i, browsers[i][0], browsers[i][1]);
  }
  index_browsers (&browsers_index, browsers_hash, len);

  if (!conf.browsers_file)
    return;

  /* could not open browsers file */
  if ((file = fopen (conf.browsers_file, "r")) == NULL)
    FATAL ("Unable to open browser's file: %s", strerror (errno));

  conf.user_browsers_hash = xmalloc (MAX_CUSTOM_BROWSERS * sizeof (char **));
  /* load hash from the user's given browsers file  */
  while (fgets (line, sizeof line, file) != NULL) {
    while (line[0] == ' ' || line[0] == '\t')
      memmove (line, line + 1, strlen (line));
    n++;

    if (line[0] == '\n' || line[0] == '\r' || line[0] == '#')
      continue;
    if (conf.browsers_hash_idx >= MAX_CUSTOM_BROWSERS)
      FATAL ("Maximum number of custom browsers has been reached");
    parse_browser_token (conf.user_browsers_hash, line, n);
  }
  fclose (file);
  if (conf.browsers_hash_idx)
    index_browsers (&user_browsers_index, conf.user_browsers_hash, conf.browsers_hash_idx);
}

/* Check whether a browser type belongs to a crawler category.
 *
 * On success, non-zero is returned.
 * On failure, 0 is returned. */
int
is_crawler_type (const char *type) {
  if (type == NULL)
    return 0;

  return !strcmp (type, BROWSER_TYPE_CRAWLERS) || !strcmp (type, BROWSER_TYPE_AI_CRAWLERS);
}

/* Determine if the user-agent is a crawler.
 *
 * On error or is not a crawler, 0 is returned.
 * If it is a crawler, 1 is returned . */
int
is_crawler (const char *agent) {
  char btype[BROWSER_TYPE_LEN];
  char *browser, *a;

  if (agent == NULL || *agent == '\0')
    return 0;

  if ((a = xstrdup (agent), browser = verify_browser (a, btype)) != NULL)
    free (browser);
  free (a);

  return is_crawler_type (btype);
}

/* Return the Opera 15 and beyond.
 *
 * On success, the opera string and version is returned. */
static char *
parse_opera (char *token) {
  char *val = xmalloc (snprintf (NULL, 0, "Opera%s", token) + 1);
  sprintf (val, "Opera%s", token);

  return val;
}

/* Return the length of a dotted version, or zero for a malformed token. */
static size_t
get_safari_version_len (const char *str) {
  const char *p = str;
  size_t digits;

  for (;;) {
    if (!(digits = strspn (p, "0123456789")))
      return 0;
    p += digits;
    if (*p != '.')
      break;
    p++;
  }
  return (!*p || strchr (" +;)\\", *p)) ? (size_t) (p - str) : 0;
}

/* Safari reports its release in Version/ and its build in Safari/, with
 * an optional Mobile/ token between them. Return NULL to fall back to
 * the original browser token when either number is missing. */
static char *
parse_safari (const char *str, const char *match) {
  const char *version = strstr (str, "Version/"), *build = match + strlen ("Safari/");
  size_t vlen, blen, len;
  char *val;

  if (!version || version >= match || !strchr (" +", match[-1]))
    return NULL;
  if (version != str && !strchr (" +", version[-1]))
    return NULL;
  version += strlen ("Version/");
  if (!(vlen = get_safari_version_len (version)) || !(blen = get_safari_version_len (build)))
    return NULL;

  len = sizeof ("Safari  ()") + vlen + blen;
  val = xmalloc (len);
  snprintf (val, len, "Safari %.*s (%.*s)", (int) vlen, version, (int) blen, build);
  return val;
}

/* Given the original user agent string, and a partial crawler match, iterate
 * back until the next delimiter is found and return occurrence.
 *
 * On error when attempting to extract crawler, NULL is returned.
 * If a possible crawler string is matched, then possible bot is returned . */
static char *
parse_crawler (char *str, char *match, char *type) {
  char *ptr = NULL;
  int found = 0;

  while (match != str) {
    match--;
    if (*match == ' ' || *match == '+' || match == str) {
      found = 1;
      break;
    }
  }

  /* same addr */
  if (!found && match == str)
    return NULL;

  /* account for the previous +|space */
  if (found && match != str)
    match++;

  if ((ptr = strpbrk (match, "; ")))
    *ptr = '\0';
  /* empty string after parsing it */
  if (*match == '\0')
    return NULL;

  xstrncpy (type, BROWSER_TYPE_CRAWLERS, BROWSER_TYPE_LEN);

  return xstrdup (match);
}

/* If the following string matches are found within user agent, then it's
 * highly likely it's a possible crawler.
 * Note that this could certainly return false positives.
 *
 * If no occurrences are found, NULL is returned.
 * If an occurrence is found, a pointer to the match is returned . */
static char *
check_http_crawler (char *str) {
  char *match = NULL;

  /* e.g., compatible; bingbot/2.0; +http://www.bing.com/bingbot.htm */
  if ((match = strstr (str, "; +http")))
    return match;
  /* compatible; UptimeRobot/2.0; http://www.uptimerobot.com/ */
  if ((match = strstr (str, "; http")))
    return match;
  /* Slack-ImgProxy (+https://api.slack.com/robots) */
  if ((match = strstr (str, " (+http")))
    return match;
  /*  TurnitinBot/3.0 (http://www.turnitin.com/robot/crawlerinfo.html) */
  if ((match = strstr (str, " (http")))
    return match;
  /* w3c e.g., (compatible;+Googlebot/2.1;++http://www.google.com/bot.html) */
  if ((match = strstr (str, ";++http")))
    return match;
  return NULL;
}

/* Parse the given user agent match and extract the browser string.
 *
 * If no match, the original match is returned.
 * Otherwise the parsed browser is returned. */
static char *
parse_browser (char *match, char *type, int i, char ***hash) {
  char *b = NULL, *ptr = NULL, *slh = NULL, *op = NULL;
  size_t cnt = 0, space = 0;

  match = char_replace (match, '+', '-');
  /* Check if there are spaces in the token string, that way strpbrk
   * does not stop at the first space within the token string */
  if ((cnt = count_matches (hash[i][0], ' ')) && (b = match)) {
    while (space++ < cnt && (b = strchr (b, ' ')))
      b++;
  } else
    b = match;

  xstrncpy (type, hash[i][1], BROWSER_TYPE_LEN);
  /* Internet Explorer 11 */
  if (strstr (match, "rv:11") && strstr (match, "Trident/7.0")) {
    return alloc_string ("MSIE/11.0");
  }
  /* Opera +15 uses OPR/#, which an edition may follow, e.g., "(Edition GX)" */
  if ((op = strstr (match, "OPR/")) != NULL && (slh = strchr (op, '/'))) {
    slh[1 + strspn (slh + 1, "0123456789.")] = '\0';
    return parse_opera (slh);
  }
  /* Opera has the version number at the end */
  if ((op = strstr (match, "Opera")) && (slh = strrchr (match, '/')) && op + 5 <= slh) {
    memmove (op + 5, slh, strlen (slh) + 1);
  }
  /* IE Old */
  if (strstr (match, "MSIE") != NULL) {
    if ((ptr = strpbrk (match, ";)-")) != NULL)
      *ptr = '\0';
    match = char_replace (match, ' ', '/');
  }
  /* all others */
  else if ((ptr = strpbrk (b ? b : match, ";) \\")) != NULL) {
    *ptr = '\0';
  }

  return alloc_string (match);
}

/* Given a user agent, determine the browser used.
 *
 * On error, NULL is returned.
 * On success, a malloc'd  string containing the browser is returned. */
char *
verify_browser (char *str, char *type) {
  char *match = NULL, *token = NULL;
  int i = 0;

  if (str == NULL || *str == '\0')
    return NULL;

  /* check user's list */
  if (conf.browsers_hash_idx &&
      (match = find_browser (&user_browsers_index, conf.user_browsers_hash, conf.browsers_hash_idx,
                             str, &i)))
    return parse_browser (match, type, i, conf.user_browsers_hash);

  /* fallback to default browser list */
  if ((match = find_browser (&browsers_index, browsers_hash, ARRAY_SIZE (browsers), str, &i))) {
    if (!strncmp (match, "Safari/", 7) && (token = parse_safari (str, match))) {
      xstrncpy (type, browsers_hash[i][1], BROWSER_TYPE_LEN);
      return token;
    }
    return parse_browser (match, type, i, browsers_hash);
  }

  /* try heuristics */
  if ((match = check_http_crawler (str)) && (token = parse_crawler (str, match, type)))
    return token;

  if (conf.unknowns_log)
    LOG_UNKNOWNS (("%-7s%s\n", "[BR]", str));

  if (conf.unknowns_as_crawlers && strcmp (type, BROWSER_TYPE_CRAWLERS))
    xstrncpy (type, BROWSER_TYPE_CRAWLERS, BROWSER_TYPE_LEN);
  else
    xstrncpy (type, "Unknown", BROWSER_TYPE_LEN);

  return alloc_string ("Unknown");
}
