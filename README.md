GoAccess [![C build](https://github.com/allinurl/goaccess/actions/workflows/build-test.yml/badge.svg)](https://github.com/allinurl/goaccess/actions/workflows/build-test.yml) [![GoAccess](https://goaccess.io/badge)](https://goaccess.io)
========

## What is it? ##
GoAccess is an open source, real-time web log analyzer and interactive viewer
that runs in a terminal on *nix systems or directly in your browser. Designed
with system administrators, DevOps engineers, and security professionals in
mind, it delivers fast, actionable HTTP statistics and visual server reports on
the fly. GoAccess parses your web server logs in real time and presents the
data directly in the terminal or via a live HTML dashboard, making it easy to
monitor traffic, detect anomalies, and troubleshoot issues instantly.

More info at: [https://goaccess.io](https://goaccess.io/?src=gh).

[![GoAccess Terminal Dashboard](https://goaccess.io/images/goaccess-real-time-term-gh-2026-1.png?2026021201)](https://goaccess.io/)
[![GoAccess HTML Dashboard](https://goaccess.io/images/goaccess-real-time-html-gh-2026.png?2026021201)](https://rt.goaccess.io/?src=gh)

## Features ##
GoAccess parses web logs and displays the results in the terminal or an HTML,
JSON, or CSV report. Features include:

* **Completely Real Time**<br>
  Follow incoming traffic with terminal updates every 200 ms and real-time
  HTML updates every second by default.

* **Minimal Configuration needed**<br>
  You can just run it against your access log file, pick the log format and let
  GoAccess parse the access log and show you the stats.

* **Track Application Response Time**<br>
  Track the time taken to serve the request. Extremely useful if you want to
  track pages that are slowing down your site.

* **WebSocket Authentication:**<br>
  GoAccess offers enhanced WebSocket authentication, supporting local and
  external JWT verification, with secure token refresh capabilities and seamless
  integration with external authentication systems. Verified tokens are tracked
  to their `exp` claim and the connection is closed once they expire.

* **Nearly All Web Log Formats**<br>
  GoAccess allows any custom log format string.  Predefined options include,
  Apache, Nginx, Amazon S3, Elastic Load Balancing, CloudFront, etc.

* **Incremental Log Processing**<br>
  Need data persistence? GoAccess has the ability to process logs incrementally
  through the on-disk persistence options.

* **Minimal dependencies**<br>
  GoAccess is written in C, with ncurses as its required library. Optional
  libraries enable geolocation, TLS, JWT authentication, and gzip input.
  It includes its own [WebSocket server](https://gwsocket.io/).

* **Visitors**<br>
  Determine the amount of hits, visitors, bandwidth, and metrics for slowest
  running requests by the hour, or date.

* **Overall Comparisons**<br>
  Compare traffic, visitors, bandwidth and errors across completed hours or
  days in the terminal or HTML report, with interactive charts in HTML.
  Choose windows from one hour to 30 days with `--compare-window`.
  Comparison history is bounded by the chosen limit.

* **Metrics per Virtual Host**<br>
  Have multiple Virtual Hosts (Server Blocks)? It features a panel that
  displays which virtual host is consuming most of the web server resources.

* **IP Version**<br>
  Break down requests, visitors and bandwidth by IPv4 and IPv6, without
  requiring a geolocation database.

* **UTM Campaign Tracking**<br>
  Breaks down campaign traffic by medium, source, campaign, content and term,
  all extracted from the requested URL.

* **Bot and Crawler Classification**<br>
  Keeps AI crawlers and Fediverse (ActivityPub) traffic in their own
  categories, separate from traditional search engine crawlers.

* **TLS Settings**<br>
  Reports the negotiated protocol, cipher suite and key exchange group when
  `%K`, `%k` and `%g` are part of the log format.

* **ASN (Autonomous System Number mapping)**<br>
  Great for detecting malicious traffic patterns and block them accordingly.
  Whole networks can also be dropped as they are parsed with `--exclude-asn`,
  or the report can be limited to specific networks with `--include-asn`.

* **Color Scheme Customizable**<br>
  Tailor GoAccess to suit your own color taste/schemes. Either through the
  terminal, or by simply applying the stylesheet on the HTML output.

* **Support for Large Datasets**<br>
  GoAccess features the ability to parse large logs due to its optimized
  in-memory hash tables. It has very good memory usage and pretty good
  performance. This storage has support for on-disk persistence as well.

* **Docker Support**<br>
  Ability to build GoAccess' Docker image from upstream. You can still fully
  configure it, by using Volume mapping and editing `goaccess.conf`.  See
  [Docker](https://github.com/allinurl/goaccess#docker) section below.
  There is also documentation how to use [docker-compose](./docker-compose/README.md).

### Nearly all web log formats... ###
GoAccess allows any custom log format string. Predefined options include, but
not limited to:

* Amazon CloudFront standard logs (legacy fixed schema).
* Amazon Simple Storage Service (S3)
* AWS Elastic Load Balancing
* Amazon Application Load Balancer
* Combined Log Format (XLF/ELF) Apache | Nginx
* Common Log Format (CLF) Apache
* Google Cloud Storage.
* Apache virtual hosts, with or without a colon-delimited port
* Squid Native Format.
* W3C format (IIS).
* Caddy's JSON Structured format.
* Traefik's CLF flavor

### Map data ###

The HTML report uses [Natural Earth map data](https://www.naturalearthdata.com/),
which is [in the public domain](https://www.naturalearthdata.com/about/terms-of-use/).
The bundled country map includes a local adjustment to show Crimea as part of
Ukraine, consistent with [UN General Assembly Resolution 68/262](https://docs.un.org/en/A/RES/68/262).
Preserve this adjustment when updating `resources/countries-110m.json`.
Country assignments for traffic come from the configured GeoIP database;
changing the map outlines does not change report totals.

## Why GoAccess? ##
GoAccess was designed to be a fast, terminal-based log analyzer. Its core idea
is to quickly analyze and view web server statistics in real time without
needing to use your browser (_great if you want to do a quick analysis of your
access log via SSH, or if you simply love working in the terminal_).

It also serves as a practical tool for security monitoring, making it easy to
spot suspicious activity, unusual traffic patterns, brute-force attempts,
scanners, bots, and anomalous requests directly from your logs.

While the terminal output is the default output, it has the capability to
generate a complete, self-contained, real-time [**`HTML`**](https://rt.goaccess.io/?src=gh)
report, as well as a [**`JSON`**](https://goaccess.io/json?src=gh), and
[**`CSV`**](https://goaccess.io/goaccess_csv_report.csv?src=gh) report.

You can see it more of a monitor command tool than anything else.

## Installation ##
<a href="https://repology.org/project/goaccess/versions">
    <img src="https://repology.org/badge/vertical-allrepos/goaccess.svg" alt="Packaging status" align="right">
</a>

### Build from release

GoAccess can be compiled and used on *nix systems. You need a C compiler,
`make`, and ncurses development headers. The build below also enables GeoIP2
and gzip support. On Debian or Ubuntu, install the dependencies first:

    $ sudo apt-get update
    $ sudo apt-get install build-essential libncurses-dev libmaxminddb-dev zlib1g-dev ca-certificates wget

Download, extract and compile GoAccess with:

    $ wget https://tar.goaccess.io/goaccess-1.13.1.tar.gz
    $ tar -xzvf goaccess-1.13.1.tar.gz
    $ cd goaccess-1.13.1/
    $ ./configure --enable-utf8 --enable-geoip=mmdb --with-zlib
    $ make
    # make install

For TLS and JWT WebSocket authentication, also install the OpenSSL development
package, such as `libssl-dev` on Debian/Ubuntu, and add `--with-openssl` to the
configure command. GeoIP2 needs `libmaxminddb`, and gzip input needs `zlib`.
Omit their configure options if you do not need those features.

### Build from GitHub (Development) ###

Install the source-build dependencies above, plus Git, Autoconf, Automake,
gettext, and autopoint. On Debian or Ubuntu:

    $ sudo apt-get install git autoconf automake gettext autopoint

Then clone and build the development branch. Release tarballs already include
`configure` and do not need the `autoreconf` step.

    $ git clone https://github.com/allinurl/goaccess.git
    $ cd goaccess
    $ autoreconf -fiv
    $ ./configure --enable-utf8 --enable-geoip=mmdb --with-zlib
    $ make
    # make install

### Distributions ###

It is easiest to install GoAccess on Linux using your distribution's package
manager. Package updates may follow the source release. Check the installed
version with `goaccess --version`, or build from the v1.13.1 source archive above.

#### Debian/Ubuntu ####

    # apt-get update
    # apt-get install goaccess

**Note:** Your distribution may package an older version. The official
repository below is another option for Debian and Ubuntu users.

#### Official GoAccess Debian & Ubuntu repository ####

    $ sudo apt-get update
    $ sudo apt-get install ca-certificates gnupg lsb-release wget
    $ wget -O - https://deb.goaccess.io/gnugpg.key | gpg --dearmor | sudo tee /usr/share/keyrings/goaccess.gpg >/dev/null
    $ echo "deb [signed-by=/usr/share/keyrings/goaccess.gpg arch=$(dpkg --print-architecture)] https://deb.goaccess.io/ $(lsb_release -cs) main" | sudo tee /etc/apt/sources.list.d/goaccess.list
    $ sudo apt-get update
    $ sudo apt-get install goaccess

On Debian or Ubuntu derivatives, use the codename of the underlying Debian or
Ubuntu release in the repository entry. If APT reports a missing or expired
signing key, repeat the key import above and run `sudo apt-get update`.

#### Fedora ####

    # dnf install goaccess

#### Arch ####

    # pacman -S goaccess

#### Gentoo ####

    # emerge net-analyzer/goaccess

#### macOS / Homebrew ####

    $ brew update
    $ brew install goaccess

The [Homebrew formula](https://formulae.brew.sh/formula/goaccess) includes
GeoIP2 support. Supply a compatible City, Country, or ASN database with
`--geoip-database`.

#### FreeBSD ####

    # pkg install sysutils/goaccess

#### OpenBSD ####

    # pkg_add goaccess

#### openSUSE  ####

Check the [available packages](https://software.opensuse.org/package/goaccess)
for your openSUSE release and add the listed repository if needed, then install:

    # zypper install goaccess

#### OpenIndiana ####

    # pkg install goaccess

#### pkgsrc (NetBSD, Solaris, SmartOS, ...) ####

    # pkgin install goaccess

#### Windows ####

On Windows, install a Linux distribution through
[Windows Subsystem for Linux (WSL)](https://learn.microsoft.com/en-us/windows/wsl/install),
then follow the Linux instructions above inside that distribution. GoAccess
can also run through Cygwin. See the required
[Cygwin packages](https://goaccess.io/faq#installation).

#### Docker ####

Pull the published image, then pipe an access log into GoAccess to generate a
report on the host:

    docker pull allinurl/goaccess
    cat access.log | docker run --rm -i -e LANG=$LANG allinurl/goaccess -a -o html --log-format COMBINED - > report.html

Or for a real-time report:

    tail -F access.log | docker run -p 7890:7890 --rm -i -e LANG=$LANG allinurl/goaccess -a -o html --log-format COMBINED --real-time-html - > report.html

Serve `report.html` through your web server. The browser must be able to reach
the WebSocket endpoint, directly on port 7890 or through a reverse proxy. Use
`--ws-url` if its address differs from the report host.

The real-time example publishes port 7890 without WebSocket authentication.
Protecting `report.html` alone does not restrict that port. For private reports,
see [Private reports](#private-reports).

Image updates may follow the source release. Check the image version with
`docker run --rm allinurl/goaccess --version`. See also the
[Docker Compose instructions](./docker-compose/README.md).

##### Build in isolated container

You can also build the binary for Debian based systems in an isolated container environment to prevent cluttering your local system with the development libraries:

    $ curl -L "https://github.com/allinurl/goaccess/archive/refs/heads/master.tar.gz" | tar -xz
    $ cd goaccess-master
    $ docker build -t goaccess/build.debian-12 -f Dockerfile.debian-12 .
    $ docker run -i --rm -v "$PWD:/goaccess" goaccess/build.debian-12 > goaccess-debian-12
    $ chmod +x goaccess-debian-12

Use a different output filename from the `goaccess` binary built inside the
mounted source directory. The resulting binary needs compatible runtime
libraries on the target system.

You can read more about using the docker image in [DOCKER.md](https://github.com/allinurl/goaccess/blob/master/DOCKER.md).

#### Distribution Packages ####

GoAccess requires ncurses development files and a C build toolchain. Install
the optional libraries below for the configure options you enable. Package
names may vary by distribution release.

| Distro                | NCurses         | GeoIP2 (optional)    | OpenSSL (optional) | zlib (optional) |
| --------------------- | --------------- | ------------------- | ------------------ | --------------- |
| **Ubuntu/Debian**     | libncurses-dev   | libmaxminddb-dev     | libssl-dev         | zlib1g-dev      |
| **Fedora/RHEL/CentOS** | ncurses-devel   | libmaxminddb-devel   | openssl-devel      | zlib-devel      |
| **Arch**              | ncurses         | libmaxminddb         | openssl            | zlib            |
| **Gentoo**            | sys-libs/ncurses | dev-libs/libmaxminddb | dev-libs/openssl   | sys-libs/zlib   |
| **Slackware**         | ncurses         | libmaxminddb         | openssl            | zlib            |

GeoIP2 support uses `--enable-geoip=mmdb`, TLS and JWT authentication use
`--with-openssl`, and gzip input uses `--with-zlib`. A compatible GeoIP2
database is also needed at runtime for geolocation or ASN filtering.

## Storage ##

#### Default Hash Tables ####

In-memory storage provides better performance at the cost of limiting the
dataset size to the amount of available physical memory. GoAccess uses
in-memory hash tables.  It has very good memory usage and pretty good
performance. This storage has support for on-disk persistence as well.

## Command Line / Config Options ##
See [**options**](https://goaccess.io/man#options) that can be supplied to the command or
specified in the configuration file. If specified in the configuration file, long
options need to be used without prepending `--`, with a space instead of `=`
between the option and its value, for example `compare-window 1d`.

## Usage / Examples ##
**Note**: Piping data into GoAccess won't prompt a log/date/time
configuration dialog, you will need to previously define it in your
configuration file or in the command line.

### Getting Started ###

To output to a terminal and generate an interactive report:

    # goaccess access.log

To generate an HTML report:

    # goaccess access.log -a -o report.html

To generate a JSON report file:

    # goaccess access.log -a -d -o report.json

To generate a CSV report to stdout:

    # goaccess access.log --no-csv-summary -o csv

GoAccess also allows great flexibility for real-time filtering and parsing. For
instance, to quickly diagnose issues by monitoring logs since goaccess was
started:

    # tail -f access.log | goaccess -

And even better, to filter while maintaining opened a pipe to preserve
real-time analysis, we can make use of `tail -f` and a matching pattern tool
such as `grep`, `awk`, `sed`, etc.:

    # tail -f access.log | grep -i --line-buffered 'firefox' | goaccess --log-format=COMBINED -

or to parse from the beginning of the file while maintaining the pipe opened
and applying a filter

    # tail -f -n +0 access.log | grep -i --line-buffered 'firefox' | goaccess -o report.html --real-time-html -


### Multiple Log files ###

There are several ways to parse multiple logs with GoAccess. The simplest is to
pass multiple log files to the command line:

    # goaccess access.log access.log.1

It's even possible to parse files from a pipe while reading regular files:

    # cat access.log.2 | goaccess access.log access.log.1 -

**Note**: the single dash is appended to the command line to let GoAccess
know that it should read from the pipe.

Now if we want to add more flexibility to GoAccess, we can use `zcat --force`
to read compressed and uncompressed files. For instance, if we would
like to process all log files `access.log*`, we can do:

    # zcat --force access.log* | goaccess -

_Note_: On macOS, use `gunzip -c` instead of `zcat`.

With zlib support enabled at build time, GoAccess can read `.gz` files directly:

    # goaccess access.log access.log.1.gz

### Multi-thread Support ###

Use `--jobs=<count>` (or `-j`) to enable multi-thread parsing. For example:

    # goaccess access.log -o report.html -j 4


And use `--chunk-size=<256-32768>` to adjust chunk size, the default chunk size is 1024. For example:

    # goaccess access.log -o report.html -j 4 --chunk-size=8192


### Overall comparisons ###

The overview groups metrics into Traffic, Content & Errors, and Log. It
includes Average Bytes per Request and HTTP Error Rate, with interactive
comparison charts in the HTML report.

Use `--compare-window` to compare a selected period with the preceding period
of equal length. It sets the maximum available window and the initial
selection; supported values are `off` (the default), `1h`, `6h`, `12h`, `1d`,
`3d`, `7d`, `14d` and `30d`:

    # goaccess access.log -o report.html --compare-window=1d

Use the HTML Compare selector, or `w`/`W` in the terminal, to switch between
windows within that limit. Static HTML reports can also switch windows.
Overall totals and panel date ranges stay the same.

Comparison totals and percentage changes use completed log hours or days,
excluding the hour or day in progress. With the newest log entry at 11:30, `1h` compares
10:00 to 11:00 against 09:00 to 10:00. A `1d` comparison uses the previous
calendar day against the day before it. The periods advance when a log entry
reaches the next hour or day, not simply as wall-clock time passes.

HTML charts extend into the current hour or day using the same retained
history. The interval size appears below the selector, and the newest selected
interval is labeled **In progress**. For example, at 10:02 a `6h` chart includes
the 10:00 to 10:10 interval, updating as requests arrive. The previous sample
covers its full interval, so no partial-interval percentage is shown.
Comparison totals and change badges continue to use the completed periods.
Tooltips stay open and refresh during live updates. This adds a few chart
points without increasing retention or changing the five-minute history.

Larger limits retain more history and can use more memory. Both periods need
complete history. The first partial hour or day is excluded, and `--keep-last`
can limit the available history. Increasing the limit on a restored database
requires reprocessing logs or collecting enough new data to cover both periods.
The default `off` collects no extra comparison history. Selecting Off in a
report hides comparisons while history continues to be collected up to the
startup limit.

### Real-time HTML outputs ###

GoAccess can output real-time data in a single HTML file with no external
asset dependencies. You can share the file, and live updates work while the
browser can reach the running GoAccess WebSocket server.

The process of generating a real-time HTML report is very similar to the
process of creating a static report. Only `--real-time-html` is needed to make
it real-time.

**Report access:** `--real-time-html` also starts a separate WebSocket listener
on `0.0.0.0:7890` by default, without authentication or Origin restrictions.
Clients that can reach it can read report data, even if your web server requires
a login to view the HTML. Public live reports are supported; for a private
report, protect both access paths as described [below](#private-reports).

GoAccess prints a startup warning when a TCP listener binds beyond loopback
without `--ws-auth`, including when `--origin` is set. It reports the bound
address, not whether the endpoint is internet-accessible. The warning goes to
standard error and, when configured, `--debug-file`; use `--debug-file` to retain
it with `--daemonize`.

The General panel displays Total Requests and live Req/s as separate cards
in the Log group while following live logs.
The request rate is sampled once per second from changes in Total Requests and
starts after the initial import, so historical parsing speed is not reported as
live traffic. `--html-refresh` controls how often those samples reach the
browser, not the sampling window itself.

    # goaccess access.log -o /usr/share/nginx/html/your_site/report.html --real-time-html

To view the report you can navigate to `http://your_site/report.html`.

By default, GoAccess will use the host name of the generated report.
Optionally, you can specify the URL to which the client's browser will connect
to. See [FAQ](https://goaccess.io/faq) for a more detailed example.

    # goaccess access.log -o report.html --real-time-html --ws-url=goaccess.io

By default, GoAccess listens on port 7890, to use a different port other than
7890, you can specify it as (make sure the port is opened):

    # goaccess access.log -o report.html --real-time-html --port=9870

And to bind the WebSocket server to a different address other than 0.0.0.0, you
can specify it as:

    # goaccess access.log -o report.html --real-time-html --addr=127.0.0.1

**Note**: To output real-time data over a TLS/SSL connection, build with
`--with-openssl` and use `--ssl-cert=<cert.crt>` and `--ssl-key=<priv.key>`.

WebSocket JWT authentication also requires OpenSSL support. In v1.13,
configured `--ws-auth` secrets must be at least 32 bytes long. GoAccess stops
at startup if a configured secret is missing, too short, or unreadable.
Generate a suitable random secret with `openssl rand -hex 32`, and replace
any shorter secret before upgrading. See the
[authentication options](https://goaccess.io/man#options) for local JWTs,
external verification, and token refresh.

#### Private reports ####

Use `--ws-auth` to require a valid JWT before GoAccess sends report data over
the WebSocket connection. This requires an OpenSSL-enabled build.
`--origin=https://reports.example.com` restricts browser origins; it does not
authenticate clients. `--addr=127.0.0.1` or `--addr=::1` limits TCP listening
to loopback, but loopback binding alone does not protect against browser
access to local services.

Protect generated files too. Ordinary static reports and live reports without
`--ws-auth` contain a report snapshot in the HTML, or in JavaScript when
`--external-assets` is used. Anyone who obtains those files can read that
snapshot without connecting to GoAccess. Local JWT mode omits the snapshot but
embeds an access token, so its generated files also require protection. Keep
private reports and their assets behind authentication and restrict access to
copies and backups. Opening a static report locally does not start a server.

### Filtering ###

#### Working with dates ####

Another useful pipe would be filtering dates out of the web log

The following will get all HTTP requests starting on `05/Dec/2010` until the
end of the file.

    # sed -n '/05\/Dec\/2010/,$ p' access.log | goaccess -a -

or using relative dates such as yesterdays or tomorrows day:

    # sed -n '/'$(date '+%d\/%b\/%Y' -d '1 week ago')'/,$ p' access.log | goaccess -a -

If we want to parse only a certain time-frame from DATE a to DATE b, we can do:

    # sed -n '/5\/Nov\/2010/,/5\/Dec\/2010/ p' access.log | goaccess -a -

If we want to preserve only certain amount of data and recycle storage, we can
keep only a certain number of days. For instance to keep & show the last 5
days:

    # goaccess access.log --keep-last=5

#### Virtual hosts ####

Assuming your log contains the virtual host field. For instance:

    vhost.io:80 8.8.4.4 - - [02/Mar/2016:08:14:04 -0600] "GET /shop HTTP/1.1" 200 615 "-" "Googlebot-Image/1.0"

Logs carrying the port next to the virtual host can be parsed with the
`VCOMBINED_PORT` predefined format, or `VCOMMON_PORT` for the common flavor.
Use `VCOMBINED` or `VCOMMON` when the field holds the virtual host alone:

    # goaccess vhost_access.log --log-format=VCOMBINED_PORT

And you would like to append the virtual host to the request in order to see
which virtual host the top urls belong to:

    # goaccess vhost_access.log --log-format=VCOMBINED_PORT --concat-vhost-req

The same can be done before the log reaches GoAccess:

    awk '$8=$1$8' access.log | goaccess -a -

To do the same, but also use real-time filtering and parsing:

    tail -f  access.log | unbuffer -p awk '$8=$1$8' | goaccess -a -

To exclude a list of virtual hosts you can do the following:

    # grep -v "`cat exclude_vhost_list_file`" vhost_access.log | goaccess -

#### Files, status codes and bots ####

To parse specific pages, e.g., page views, `html`, `htm`, `php`, etc. within a
request:

    # awk '$7~/\.html|\.htm|\.php/' access.log | goaccess -

Note, `$7` is the request field for the common and combined log format,
(without Virtual Host), if your log includes Virtual Host, then you probably
want to use `$8` instead. It's best to check which field you are shooting for,
e.g.:

    # tail -10 access.log | awk '{print $8}'

Or to parse a specific status code, e.g., 500 (Internal Server Error):

    # awk '$9~/500/' access.log | goaccess -

Or multiple status codes, e.g., all 3xx and 5xx:

    # tail -f -n +0 access.log | awk '$9~/3[0-9]{2}|5[0-9]{2}/' | goaccess -o out.html -

And to get an estimated overview of how many bots (crawlers) are hitting your server:

    # tail -F -n +0 access.log | grep -i --line-buffered 'bot' | goaccess -

#### Networks by ASN ####

With a GeoIP2 ASN database in place, all traffic from a given network can be
dropped as it is parsed. `--exclude-asn` can be repeated and takes either the
numeric or the AS-prefixed form:

    # goaccess access.log --geoip-database=/usr/local/share/GeoIP/GeoLite2-ASN.mmdb --exclude-asn=AS8075 --exclude-asn=15169

To do the opposite and only keep traffic from specific networks, use
`--include-asn`. Requests from any other ASN, or from addresses that don't
resolve to an ASN at all, are dropped:

    # goaccess access.log --geoip-database=/usr/local/share/GeoIP/GeoLite2-ASN.mmdb --include-asn=AS15169

ASN filters apply to records as they are read. They do not change records
already restored from persistent storage.

### Tips ###

Also, it is worth pointing out that if we want to run GoAccess at lower
priority, we can run it as:

    # nice -n 19 goaccess -f access.log -a

and if you don't want to install it on your server, you can still run it from
your local machine!

    # ssh -n root@server 'tail -f /var/log/apache2/access.log' | goaccess - --log-format=COMBINED

**Note:** SSH requires `-n` so GoAccess can read from stdin. Also, make sure to
use SSH keys for authentication as it won't work if a passphrase is required.

#### Troubleshooting ####

We receive many questions and issues that have been answered previously.

* Date/time matching problems? Check that your log format and the system locale in which you run GoAccess match. See [#1571](https://github.com/allinurl/goaccess/issues/1571#issuecomment-543186858)
* Problems with pattern matching? Spaces are often a problem, see for instance [#136](https://github.com/allinurl/goaccess/issues/136), [#1579](https://github.com/allinurl/goaccess/issues/1579)
* Other issues matching log entries: See [>200 closed issues regarding log/date/time formats](https://github.com/allinurl/goaccess/issues?q=is%3Aissue+is%3Aclosed+label%3A%22log%2Fdate%2Ftime+format%22)
* Problems with log processing? See [>111 issues regarding log processing](https://github.com/allinurl/goaccess/issues?q=is%3Aissue+is%3Aclosed+label%3Alog-processing)


#### Incremental log processing ####

GoAccess has the ability to process logs incrementally through its internal
storage and dump its data to disk. It works in the following way:

1. Save a dataset with `--persist`.
2. Load it with `--restore`. New data passed through a pipe or log file is
   appended to the restored dataset. Add `--persist` to save the updated data.

The `--http-method` and `--http-protocol` settings must match those used to
create the database because they determine how request keys are grouped. A
restore with mismatched settings is rejected, while databases created before
GoAccess recorded this metadata report a warning instead.

##### NOTES #####

GoAccess stores each file's inode, size, parsed line count, latest timestamp
and a SHA-256 fingerprint of its prefix. The fingerprint replaces raw log
snippets in persisted resume markers. Older markers are converted when the
database is next saved; use an updated GoAccess to resume from that database.

For a recognized file that has grown, GoAccess skips previously parsed lines
and processes the appended records. If the stored prefix no longer matches,
it falls back to timestamp checks to avoid counting records twice.

Piped input uses the latest persisted timestamp. Each incoming record is
checked independently, including records arriving out of order; records at
or before that timestamp are skipped.

With `--anonymize-ip`, host addresses are masked before aggregation and
persistence while distinct visitors remain separately counted. Keep the
generated `IP_PRIVACY.key` with the database when backing up or moving it;
restoration requires that key. Visitor fingerprints are pseudonymous, so
protect the database and key as sensitive data. This option does not remove
personal data from other fields, such as URLs or referrers.

##### Examples #####

    // last month access log
    # goaccess access.log.1 --persist

then, load it with

    // append this month access log, and preserve new data
    # goaccess access.log --restore --persist

To read persisted data only (without parsing new data)

    # goaccess --restore

## Contributing ##

Any help on GoAccess is welcome. The most helpful way is to try it out and give
feedback. Feel free to use the GitHub issue tracker and pull requests to
discuss and submit code changes.

You can contribute to our translations by editing the .po files directly in the [`po/` directory](https://github.com/allinurl/goaccess/tree/master/po).

If you change a `uses:` line in a workflow, update `.github/workflows/actions.lock`
too: install GitHub's extension once with
`gh extension install github/gh-actions-lock`, run `gh actions-lock` from the root
of the repository and commit the file with your change.

Enjoy!
