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

#ifndef LABELS_H_INCLUDED
#define LABELS_H_INCLUDED

#ifdef ENABLE_NLS
#include <libintl.h>

#define _(String) dgettext (PACKAGE , String)
#else
#define _(String) (String)
#endif

#define gettext_noop(String) String
#define N_(String) gettext_noop (String)

/* global lang attribute */
#define DOC_LANG                 _( "en")

/* General */
#define GEN_EXPAND_PANEL         _( "Exp. Panel")
#define GEN_HELP                 _( "Help")
#define GEN_QUIT                 _( "Quit")
#define GEN_TOTAL                _( "Total")

/* Sort Labels */
#define SORT_ASC_SEL             _( "[x] ASC [ ] DESC")
#define SORT_DESC_SEL            _( "[ ] ASC [x] DESC")

/* Overall Stats Labels */
#define T_ACTIVE_PANEL           _("[Active Panel: %1$s]")
#define T_QUIT                   _("[q]uit GoAccess")
#define T_HELP_ENTER             _("[?] Help [w] Compare [Enter] Exp. Panel")
#define T_DASH                   _( "Dashboard")
#define T_DASH_HEAD              _( "Dashboard - Overall Analyzed Requests")
#define T_HEAD                   N_( "Overall Analyzed Requests")

#define T_BW                     _( "Tx. Amount")
#define T_DATETIME               _( "Date/Time")
#define T_EXCLUDE_ASN            _( "Excl. ASN Hits")
#define T_EXCLUDE_IP             _( "Excl. IP Hits")
#define T_FAILED                 _( "Failed Requests")
#define T_GEN_TIME               _( "Log Parsing Time")
#define T_LOG                    _( "Log Size")
#define T_LOG_PATH               _( "Log Source")
#define T_REFERRER               _( "Referrers")
#define T_REQUESTS               _( "Total Requests")
#define T_REQ_PER_SEC            _( "Req/s")
#define T_STATIC_FILES           _( "Static Files")
#define T_UNIQUE404              _( "Not Found")
#define T_UNIQUE_FILES           _( "Requested URLs")
#define T_UNIQUE_VISITORS        _( "Unique Visitors")
#define T_VALID                  _( "Valid Requests")

#define T_STATIC_REQUESTS        _("Static Requests")
#define T_HTTP_ERRORS            _("HTTP 4xx/5xx")
#define HTTP_ERRORS_DESC         N_("Requests returning HTTP 4xx or 5xx status codes, including 404s. Repeated requests count individually. See HTTP Status Codes for the breakdown.")

/* Terminal Overview Labels */
#define OVERVIEW_TRAFFIC              N_("Traffic")
#define OVERVIEW_CONTENT              N_("Content & Errors")
#define OVERVIEW_LOG                  N_("Log")
#define OVERVIEW_PARSING_TIME         N_("LPT")
#define OVERVIEW_BANDWIDTH            N_("Bandwidth")
#define OVERVIEW_REPORT_LABEL         N_("Report")
#define OVERVIEW_WINDOW_LABEL         N_("Window")
#define OVERVIEW_CHANGE_LABEL         N_("Change")
#define OVERVIEW_KEYS                 N_("w next  W prev")
#define OVERVIEW_OFF_NOTE             N_("Report totals; use w/W to select a comparison.")
#define OVERVIEW_DISABLED_NOTE        N_("Report totals; comparisons disabled (--compare-window=off).")
#define OVERVIEW_HISTORY_NOTE         N_("Insufficient comparison history; showing report totals.")
#define OVERVIEW_NARROW_NOTE          N_("Off = report totals")
#define OVERVIEW_DAY_NOTE             N_("Completed days; latest log day excluded")
#define OVERVIEW_HOUR_NOTE            N_("Completed hours; latest log hour excluded")
#define OVERVIEW_UNCHANGED            N_("zero/unchanged")
#define OVERVIEW_UNAVAILABLE          N_("- unavailable")
#define OVERVIEW_NO_BASELINE          N_("n/a no baseline")
#define OVERVIEW_RESIZE_NOTE          N_("Enlarge terminal to see the overview tables.")

/* Overall Comparison Labels */
#define COMPARE_LABEL            N_("Compare")
#define COMPARE_TUI_NO_BASELINE  N_("n/a")
#define COMPARE_OFF              N_("Off")
#define COMPARE_HOUR             N_("1 hour")
#define COMPARE_SIX_HOURS        N_("6 hours")
#define COMPARE_TWELVE_HOURS     N_("12 hours")
#define COMPARE_THREE_DAYS       N_("3 days")
#define COMPARE_DAY              N_("1 day")
#define COMPARE_WEEK             N_("7 days")
#define COMPARE_FORTNIGHT        N_("14 days")
#define COMPARE_MONTH            N_("30 days")
#define COMPARE_UNAVAILABLE      N_("Insufficient history")
#define COMPARE_NO_BASELINE      N_("No previous activity")
#define COMPARE_CURRENT          N_("Selected period")
#define COMPARE_PREVIOUS         N_("Previous period")
#define COMPARE_VS               N_("vs")
#define COMPARE_HISTORY_NOTE     N_("Compares completed log hours or days. The command-line limit controls the available windows and retained history. Both periods need complete history.")
#define COMPARE_VISITORS_WINDOW  N_("Counts each IP and user-agent once within the whole period, independently of date specificity.")
#define COMPARE_LEGEND           N_("Activity over each period: solid = selected; dashed = previous")
#define COMPARE_INSPECT          N_("Hover or tap to inspect samples. When focused, use Left and Right arrows; Escape closes the tooltip.")
#define COMPARE_DISTINCT_NOTE    N_("Counts each distinct entry once within the whole period.")
#define COMPARE_DISTINCT_LEGEND  N_("Distinct entries per sample: solid = selected; dashed = previous. Sample counts can sum to more than the period total.")
#define COMPARE_TOTAL_NOTE       N_("Total Requests includes parsing failures and excluded records without retained timing information, so it has no time comparison.")
#define COMPARE_FAILED_NOTE      N_("Parsing failures may not have usable timestamps, so Failed Requests has no time comparison.")

/* Metric Labels */
#define MTRC_HITS_LBL            _( "Hits")
#define MTRC_HITS_PERC_LBL       _( "h%")
#define MTRC_VISITORS_LBL        _( "Visitors")
#define MTRC_VISITORS_SHORT_LBL  _( "Vis.")
#define MTRC_VISITORS_PERC_LBL   _( "v%")
#define MTRC_BW_LBL              _( "Tx. Amount")
#define MTRC_BW_PERC_LBL         _( "tx%")
#define MTRC_AVGTS_LBL           _( "Avg. T.S.")
#define MTRC_CUMTS_LBL           _( "Cum. T.S.")
#define MTRC_MAXTS_LBL           _( "Max. T.S.")
#define MTRC_METHODS_LBL         _( "Method")
#define MTRC_METHODS_SHORT_LBL   _( "Mtd")
#define MTRC_PROTOCOLS_LBL       _( "Protocol")
#define MTRC_PROTOCOLS_SHORT_LBL _( "Proto")
#define MTRC_CITY_LBL            _( "City")
#define MTRC_ASB_LBL             _( "ASN")
#define MTRC_COUNTRY_LBL         _( "Country")
#define MTRC_HOSTNAME_LBL        _( "Hostname")
#define MTRC_DATA_LBL            _( "Data")

#define HTML_PLOT_HITS_VIS       _( "Hits/Visitors")

/* Panel Labels and Descriptions */
#define VISITORS_HEAD                  \
  N_("Unique visitors per day")
#define VISITORS_HEAD_BOTS             \
  N_("Unique visitors per day - Including spiders")
#define VISITORS_DESC                  \
  N_("Hits having the same IP, date and agent are a unique visit.")
#define VISITORS_LABEL                 \
  N_("Visitors")

#define REQUESTS_HEAD                  \
  N_("Requested URLs")
#define REQUESTS_DESC                  \
  N_("Requests by URL")
#define REQUESTS_LABEL                 \
  N_("Requests")

#define REQUESTS_STATIC_HEAD           \
  N_("Static Requests")
#define REQUESTS_STATIC_DESC           \
  N_("Static requests by URL")
#define REQUESTS_STATIC_LABEL          \
  N_("Static Requests")

#define VISIT_TIMES_HEAD               \
  N_("Time Distribution")
#define VISIT_TIMES_DESC               \
  N_("Requests by time of day")
#define VISIT_TIMES_LABEL              \
  N_("Time")

#define VIRTUAL_HOSTS_HEAD             \
  N_("Virtual Hosts")
#define VIRTUAL_HOSTS_DESC             \
  N_("Requests by virtual host")
#define VIRTUAL_HOSTS_LABEL            \
  N_("Virtual Hosts")

#define REMOTE_USER_HEAD               \
  N_("Remote User (HTTP authentication)")
#define REMOTE_USER_DESC               \
  N_("Requests by authenticated user")
#define REMOTE_USER_LABEL              \
  N_("Remote User")

#define CACHE_STATUS_HEAD               \
  N_("The cache status of the object served")
#define CACHE_STATUS_DESC               \
  N_("Requests by cache status")
#define CACHE_STATUS_LABEL              \
  N_("Cache Status")

#define NOT_FOUND_HEAD                 \
  N_("Not Found URLs (404s)")
#define NOT_FOUND_DESC                 \
  N_("Requests for URLs not found (404s)")
#define NOT_FOUND_LABEL                \
  N_("Not Found")

#define HOSTS_HEAD                     \
  N_("Visitor Hostnames and IPs")
#define HOSTS_DESC                     \
  N_("Requests by visitor hostname or IP address")
#define HOSTS_LABEL                    \
  N_("Hosts")

#define OS_HEAD                        \
  N_("Operating Systems")
#define OS_DESC                        \
  N_("Requests by operating system")
#define OS_LABEL                       \
  N_("OS")

#define BROWSERS_HEAD                  \
  N_("Browsers")
#define BROWSERS_DESC                  \
  N_("Requests by browser")
#define BROWSERS_LABEL                 \
  N_("Browsers")

#define REFERRERS_HEAD                 \
  N_("Referrer URLs")
#define REFERRERS_DESC                 \
  N_("Requests by referrer URL")
#define REFERRERS_LABEL                \
  N_("Referrers")

#define REFERRING_SITES_HEAD           \
  N_("Referring Sites")
#define REFERRING_SITES_DESC           \
  N_("Requests by referring site")
#define REFERRING_SITES_LABEL          \
  N_("Referring Sites")

#define GEO_LOCATION_HEAD              \
  N_("Geo Location")
#define GEO_LOCATION_DESC              \
  N_("Requests by geographic location")
#define GEO_LOCATION_LABEL             \
  N_("Geo Location")

#define ASN_HEAD                 \
  N_("ASN")
#define ASN_DESC                 \
  N_("Autonomous System Numbers/Organizations (ASNs)")
#define ASN_LABEL                \
  N_("ASN")

#define STATUS_CODES_HEAD              \
  N_("HTTP Status Codes")
#define STATUS_CODES_DESC              \
  N_("Requests by HTTP status code")
#define STATUS_CODES_LABEL             \
  N_("Status Codes")

#define MIME_TYPE_HEAD                 \
  N_("MIME Types")
#define MIME_TYPE_DESC                 \
  N_("Requests by media type")
#define MIME_TYPE_LABEL                \
  N_("MIME Types")

#define TLS_TYPE_HEAD				\
  N_("Encryption settings")
#define TLS_TYPE_DESC                 \
  N_("TLS version, cipher suite, and key exchange group")
#define TLS_TYPE_LABEL                \
  N_("TLS Settings")

#define UTM_CAMPAIGNS_HEAD            \
  N_("UTM Campaigns")
#define UTM_CAMPAIGNS_DESC            \
  N_("Medium > Source > Campaign > Content > Term with optional campaign attributes")
#define UTM_CAMPAIGNS_LABEL           \
  N_("UTM Campaigns")

#define UTM_MEDIUM_NOT_SET            \
  N_("(utm_medium not set)")
#define UTM_SOURCE_NOT_SET            \
  N_("(utm_source not set)")
#define UTM_CAMPAIGN_NOT_SET          \
  N_("(utm_campaign not set)")
#define UTM_CONTENT_NOT_SET           \
  N_("(utm_content not set)")
#define UTM_TERM_NOT_SET              \
  N_("(utm_term not set)")

#define IP_VERSION_HEAD               \
  N_("IP Version")
#define IP_VERSION_DESC               \
  N_("Client address family from the access log")
#define IP_VERSION_LABEL              \
  N_("IP Version")

/* Find Labels */
#define CISENSITIVE                    \
  _("[ ] case sensitive")
#define CSENSITIVE                     \
  _("[x] case sensitive")
#define FIND_DESC                      \
  _("Regex allowed - ^g to cancel - TAB switch case")
#define FIND_HEAD                      \
  _("Find pattern in all views")

/* Config Dialog */
#define CONFDLG_HEAD                   \
  _("Log Format Configuration")
#define CONFDLG_KEY_HINTS              \
  _("[SPACE] to toggle - [ENTER] to proceed - [q] to quit")
#define CONFDLG_LOG_FORMAT             \
  _("Log Format - [c] to add/edit format")
#define CONFDLG_DATE_FORMAT            \
  _("Date Format - [d] to add/edit format")
#define CONFDLG_TIME_FORMAT            \
  _("Time Format - [t] to add/edit format")
#define CONFDLG_DESC                   \
  _("[UP/DOWN] to scroll - [q] to close window")

/* Agents Dialog */
#define AGENTSDLG_DESC                 \
  _("[UP/DOWN] to scroll - [q] to close window")
#define AGENTSDLG_HEAD                 \
  _("User Agents for %1$s")

/* Color Scheme Dialog */
#define SCHEMEDLG_HEAD                 \
  _("Scheme Configuration")
#define SCHEMEDLG_DESC                 \
  _("[ENTER] to use scheme - [q]uit")

/* Sort Dialog */
#define SORTDLG_HEAD                   \
  _("Sort active module by")
#define SORTDLG_DESC                   \
  _("[ENTER] select - [TAB] sort - [q]uit")

/* Help TUI Dialog */
#define HELPDLG_HEAD                   \
  _("GoAccess Quick Help")
#define HELPDLG_DESC                   \
  _("[UP/DOWN] to scroll - [q] to quit")

/* Persistence Warning Dialog */
#define PERSISTDLG_HEAD                \
  _("Persistence Warning")
#define PERSISTDLG_GROUPING            \
  _("This database predates request-grouping metadata.\n" \
    "--http-method and --http-protocol cannot be validated.\n" \
    "Rebuild it if request rows are grouped unexpectedly.")
#define INFO_LEGACY_IP_MASK            \
  _("This database uses legacy IP anonymization. IPv4-mapped IPv6 addresses remain grouped under ::. " \
    "Rebuild from the original logs in an empty --db-path to group them by IPv4 network.")
#define T_LEGACY_IP_MASK               \
  _("Legacy masking groups IPv4-mapped hosts under ::. Rebuild from logs to change.")
#define T_LEGACY_IP_MASK_SHORT         \
  _("Legacy mask groups mapped IPs under ::")

/* Storage Built-in Option */
#define BUILT_WITH_DEFHASH             \
  _("In-Memory with On-Disk Persistent Storage.")

/* Common UI Errors */
#define ERR_FORMAT_HEADER              \
  _("Format Errors - Verify your log/date/time format")
#define HINT_INVALID_REQUESTS          \
  _("Use --invalid-requests option to store such lines in a file.")
#define ERR_FORMAT_NO_DATE_FMT         \
  _("No date format was found on your conf file.")
#define ERR_FORMAT_NO_LOG_FMT          \
  _("No log format was found on your conf file.")
#define ERR_FORMAT_NO_TIME_FMT         \
  _("No time format was found on your conf file.")
#define ERR_NODEF_CONF_FILE            \
  _("No default config file found.")
#define ERR_NODEF_CONF_FILE_DESC       \
  _("You may specify one with")
#define ERR_PARSED_NLINES_DESC         \
  _("producing the following errors")
#define ERR_PARSED_NLINES              \
  _("Parsed %1$d lines")
#define ERR_PLEASE_REPORT              \
  _("Please report it by opening an issue on GitHub")
#define ERR_FORMAT_NO_TIME_FMT_DLG     \
  _("Select a time format.")
#define ERR_FORMAT_NO_DATE_FMT_DLG     \
  _("Select a date format.")
#define ERR_FORMAT_NO_LOG_FMT_DLG      \
  _("Select a log format.")
#define ERR_PANEL_DISABLED             \
  _("'%1$s' panel is disabled")
#define ERR_NO_DATA_PASSED             \
  _("No input data was provided nor was there data to restore.")
#define ERR_LOG_REALLOC_FAILURE_MSG    \
  _("Unable to allocate memory for a log instance.")
#define ERR_LOG_NOT_FOUND_MSG          \
  _("Unable to find the given log.")

/* Other */
#define INFO_MORE_INFO                 \
  _("For more details visit")
#define INFO_LAST_UPDATED              \
  _("Last Updated")
#define INFO_WS_READY_FOR_CONN         \
  _("WebSocket server ready to accept new client connections")

#define INFO_HELP_FOLLOWING_OPTS       \
  _("The following options can also be supplied to the command")
#define INFO_HELP_EXAMPLES             \
  _("Examples can be found by running")

#define HTML_REPORT_TITLE              \
  _( "Server Statistics")
#define HTML_REPORT_NAV_THEME          \
  N_("Theme")
#define HTML_REPORT_NAV_DARK_GRAY      \
  N_("Dark Gray")
#define HTML_REPORT_NAV_BRIGHT         \
  N_("Bright")
#define HTML_REPORT_NAV_DARK_BLUE      \
  N_("Dark Blue")
#define HTML_REPORT_NAV_DARK_PURPLE    \
  N_("Dark Purple")
#define HTML_REPORT_NAV_PANELS         \
  N_("Panels")
#define HTML_REPORT_NAV_ITEMS_PER_PAGE \
  N_("Items per Page")
#define HTML_REPORT_NAV_TABLES         \
  N_("Tables")
#define HTML_REPORT_NAV_DISPLAY_TABLES \
  N_("Display Tables")
#define HTML_REPORT_NAV_AH_SMALL       \
  N_("Auto-Hide on Small Devices")
#define HTML_REPORT_NAV_AH_SMALL_TITLE \
  N_("Automatically hide tables on small screen devices")
#define HTML_REPORT_NAV_TOGGLE_PANEL   \
  N_("Toggle Panel")
#define HTML_REPORT_NAV_LAYOUT         \
  N_("Layout")
#define HTML_REPORT_NAV_HOR            \
  N_("Horizontal")
#define HTML_REPORT_NAV_VER            \
  N_("Vertical")
#define HTML_REPORT_NAV_WIDE           \
  N_("WideScreen")
#define HTML_REPORT_NAV_FILE_OPTS      \
  N_("File Options")
#define HTML_REPORT_NAV_EXPORT_JSON    \
  N_("Export as JSON")
#define HTML_REPORT_PANEL_PANEL_OPTS   \
  N_("Panel Options")
#define HTML_REPORT_PANEL_PREVIOUS     \
  N_("Previous")
#define HTML_REPORT_PANEL_NEXT         \
  N_("Next")
#define HTML_REPORT_PANEL_FIRST        \
  N_("First")
#define HTML_REPORT_PANEL_LAST         \
  N_("Last")
#define HTML_REPORT_PANEL_CHART_OPTS   \
  N_("Chart Options")
#define HTML_REPORT_PANEL_CHART        \
  N_("Chart")
#define HTML_REPORT_PANEL_TYPE         \
  N_("Type")
#define HTML_REPORT_PANEL_AREA_SPLINE  \
  N_("Area Spline")
#define HTML_REPORT_PANEL_BAR          \
  N_("Bar")
#define HTML_REPORT_PANEL_WMAP         \
  N_("World Map")
#define HTML_REPORT_PANEL_GMAP         \
  N_("Azimuthal/Globe")
#define HTML_REPORT_PANEL_PLOT_METRIC  \
  N_("Plot Metric")
#define HTML_REPORT_PANEL_TABLE_COLS   \
  N_("Table Columns")

/* Status Codes */
#define STATUS_CODE_0XX               \
  N_("0xx Unofficial Codes")
#define STATUS_CODE_1XX               \
  N_("1xx Informational")
#define STATUS_CODE_2XX               \
  N_("2xx Success")
#define STATUS_CODE_3XX               \
  N_("3xx Redirection")
#define STATUS_CODE_4XX               \
  N_("4xx Client Errors")
#define STATUS_CODE_5XX               \
  N_("5xx Server Errors")

#define STATUS_CODE_0                 \
  N_("0 - Caddy: Unhandled - No configured routes")
#define STATUS_CODE_100               \
  N_("100 - Continue: Server received the initial part of the request")
#define STATUS_CODE_101               \
  N_("101 - Switching Protocols: Client asked to switch protocols")
#define STATUS_CODE_200               \
  N_("200 - OK: The request sent by the client was successful")
#define STATUS_CODE_201               \
  N_("201 - Created: The request has been fulfilled and created")
#define STATUS_CODE_202               \
  N_("202 - Accepted: The request has been accepted for processing")
#define STATUS_CODE_203               \
  N_("203 - Non-authoritative Information: Response from a third party")
#define STATUS_CODE_204               \
  N_("204 - No Content: Request did not return any content")
#define STATUS_CODE_205               \
  N_("205 - Reset Content: Server asked the client to reset the document")
#define STATUS_CODE_206               \
  N_("206 - Partial Content: The partial GET has been successful")
#define STATUS_CODE_207               \
  N_("207 - Multi-Status: WebDAV; RFC 4918")
#define STATUS_CODE_208               \
  N_("208 - Already Reported: WebDAV; RFC 5842")
#define STATUS_CODE_218               \
  N_("218 - This is fine: Apache servers. A catch-all error condition")
#define STATUS_CODE_300               \
  N_("300 - Multiple Choices: Multiple options for the resource")
#define STATUS_CODE_301               \
  N_("301 - Moved Permanently: Resource has permanently moved")
#define STATUS_CODE_302               \
  N_("302 - Moved Temporarily (redirect)")
#define STATUS_CODE_303               \
  N_("303 - See Other Document: The response is at a different URI")
#define STATUS_CODE_304               \
  N_("304 - Not Modified: Resource has not been modified")
#define STATUS_CODE_305               \
  N_("305 - Use Proxy: Can only be accessed through the proxy")
#define STATUS_CODE_307               \
  N_("307 - Temporary Redirect: Resource temporarily moved")
#define STATUS_CODE_308               \
  N_("308 - Permanent Redirect")
#define STATUS_CODE_400               \
  N_("400 - Bad Request: The syntax of the request is invalid")
#define STATUS_CODE_401               \
  N_("401 - Unauthorized: Request needs user authentication")
#define STATUS_CODE_402               \
  N_("402 - Payment Required")
#define STATUS_CODE_403               \
  N_("403 - Forbidden: Server is refusing to respond to it")
#define STATUS_CODE_404               \
  N_("404 - Not Found: Requested resource could not be found")
#define STATUS_CODE_405               \
  N_("405 - Method Not Allowed: Request method not supported")
#define STATUS_CODE_406               \
  N_("406 - Not Acceptable")
#define STATUS_CODE_407               \
  N_("407 - Proxy Authentication Required")
#define STATUS_CODE_408               \
  N_("408 - Request Timeout: Server timed out waiting for the request")
#define STATUS_CODE_409               \
  N_("409 - Conflict: Conflict in the request")
#define STATUS_CODE_410               \
  N_("410 - Gone: Resource requested is no longer available")
#define STATUS_CODE_411               \
  N_("411 - Length Required: Invalid Content-Length")
#define STATUS_CODE_412               \
  N_("412 - Precondition Failed: Server does not meet preconditions")
#define STATUS_CODE_413               \
  N_("413 - Payload Too Large")
#define STATUS_CODE_414               \
  N_("414 - Request-URI Too Long")
#define STATUS_CODE_415               \
  N_("415 - Unsupported Media Type: Media type is not supported")
#define STATUS_CODE_416               \
  N_("416 - Requested Range Not Satisfiable: Cannot supply that portion")
#define STATUS_CODE_417               \
  N_("417 - Expectation Failed")
#define STATUS_CODE_418               \
  N_("418 - I'm a teapot")
#define STATUS_CODE_419               \
  N_("419 - Page Expired: Laravel Framework when a CSRF Token is missing")
#define STATUS_CODE_420               \
  N_("420 - Method Failure: Spring Framework when a method has failed")
#define STATUS_CODE_421               \
  N_("421 - Misdirected Request")
#define STATUS_CODE_422               \
  N_("422 - Unprocessable Entity due to semantic errors: WebDAV")
#define STATUS_CODE_423               \
  N_("423 - The resource that is being accessed is locked")
#define STATUS_CODE_424               \
  N_("424 - Failed Dependency: WebDAV")
#define STATUS_CODE_426               \
  N_("426 - Upgrade Required: Client should switch to a different protocol")
#define STATUS_CODE_428               \
  N_("428 - Precondition Required")
#define STATUS_CODE_429               \
  N_("429 - Too Many Requests: The user has sent too many requests")
#define STATUS_CODE_430               \
  N_("430 - Request Header Fields Too Large: Too many URLs are requested within a certain time frame")
#define STATUS_CODE_431               \
  N_("431 - Request Header Fields Too Large")
#define STATUS_CODE_440               \
  N_("440 - Login Time-out: The client's session has expired")
#define STATUS_CODE_449               \
  N_("449 - Retry With: The server cannot honour the request")
#define STATUS_CODE_450               \
  N_("450 - Blocked by Windows Parental Controls: The Microsoft extension code indicated")
#define STATUS_CODE_451               \
  N_("451 - Unavailable For Legal Reasons")
#define STATUS_CODE_444               \
  N_("444 - (Nginx) Connection closed without sending any headers")
#define STATUS_CODE_460               \
  N_("460 - AWS Elastic Load Balancing: Client closed the connection ")
#define STATUS_CODE_463               \
  N_("463 - AWS Elastic Load Balancing: The load balancer received more than 30 IP addresses")
#define STATUS_CODE_464               \
  N_("464 - AWS Elastic Load Balancing: Incompatible protocol versions")
#define STATUS_CODE_494               \
  N_("494 - (Nginx) Request Header Too Large")
#define STATUS_CODE_495               \
  N_("495 - (Nginx) SSL client certificate error")
#define STATUS_CODE_496               \
  N_("496 - (Nginx) Client didn't provide certificate")
#define STATUS_CODE_497               \
  N_("497 - (Nginx) HTTP request sent to HTTPS port")
#define STATUS_CODE_498               \
  N_("498 - Invalid Token: an expired or otherwise invalid token")
#define STATUS_CODE_499               \
  N_("499 - (Nginx) Connection closed by client while processing request")
#define STATUS_CODE_500               \
  N_("500 - Internal Server Error")
#define STATUS_CODE_501               \
  N_("501 - Not Implemented")
#define STATUS_CODE_502               \
  N_("502 - Bad Gateway: Received an invalid response from the upstream")
#define STATUS_CODE_503               \
  N_("503 - Service Unavailable: The server is currently unavailable")
#define STATUS_CODE_504               \
  N_("504 - Gateway Timeout: The upstream server failed to send request")
#define STATUS_CODE_505               \
  N_("505 - HTTP Version Not Supported")
#define STATUS_CODE_509               \
  N_("509 - Bandwidth Limit Exceeded: The server has exceeded the bandwidth")
#define STATUS_CODE_520               \
  N_("520 - CloudFlare - Web server is returning an unknown error")
#define STATUS_CODE_521               \
  N_("521 - CloudFlare - Web server is down")
#define STATUS_CODE_522               \
  N_("522 - CloudFlare - Connection timed out")
#define STATUS_CODE_523               \
  N_("523 - CloudFlare - Origin is unreachable")
#define STATUS_CODE_524               \
  N_("524 - CloudFlare - A timeout occurred")
#define STATUS_CODE_525               \
  N_("525 - SSL Handshake Failed: Cloudflare could not negotiate a SSL/TLS handshake")
#define STATUS_CODE_526               \
  N_("526 - Invalid SSL Certificate: Cloudflare could not validate the SSL certificate")
#define STATUS_CODE_527               \
  N_("527 - Railgun Error: An interrupted connection")
#define STATUS_CODE_529               \
  N_("529 - Site is overloaded: A site can not process the request")
#define STATUS_CODE_530               \
  N_("530 - Site is frozen: A site has been frozen due to inactivity")
#define STATUS_CODE_540               \
  N_("540 - Temporarily Disabled: The requested endpoint has been temporarily disabled")
#define STATUS_CODE_561               \
  N_("561 - Unauthorized: An error around authentication")
#define STATUS_CODE_598               \
  N_("598 - Network read timeout error: some HTTP proxies to signal a network read timeout")
#define STATUS_CODE_599               \
  N_("599 - Network Connect Timeout Error: An error used by some HTTP proxies")
#define STATUS_CODE_783               \
  N_("783 - Unexpected Token: The request includes a JSON syntax error")

/* Menu buttons */
#define HTML_REPORT_NAV_BUTTON_MENU                 \
N_("Menu")
#define HTML_REPORT_NAV_BUTTON_SETTINGS             \
N_("Settings")
#define HTML_REPORT_WEBSOCKET_STATUS_CONNECTED      \
N_("WebSocket Status: Connected")
#define HTML_REPORT_WEBSOCKET_STATUS_DISCONNECTED   \
N_("WebSocket Status: Disconnected")

/* Live comparison chart intervals */
#define COMPARE_CURRENT_INTERVAL  N_("Selected interval")
#define COMPARE_PREVIOUS_INTERVAL N_("Previous interval")
#define COMPARE_IN_PROGRESS       N_("In progress")
#define COMPARE_INTERVAL          N_("Interval: %s")
#define COMPARE_COMPLETED_NOTE    N_("Comparison totals and changes use completed periods.")
#define COMPARE_LIVE_HOUR         N_("Charts also include the current hour, with the latest interval in progress.")
#define COMPARE_LIVE_DAY          N_("Charts also include the current day, with the latest interval in progress.")

#endif // for #ifndef LABELS_H
