#!/bin/sh
set -eu

goaccess=$1
case $goaccess in
  /*) ;;
  *) goaccess=$PWD/$goaccess ;;
esac

workdir=$(mktemp -d)
trap 'rm -rf "$workdir"' EXIT
cd "$workdir"

logfile='virtual "blue", access.log'
printf '%s\n' '192.0.2.10 - - [01/Jul/2013:06:20:38 -0500] "GET / HTTP/1.1" 200 1 "-" "csv-test"' > access.log
if ! mv access.log "$logfile" 2>/dev/null; then
  printf '%s\n' 'Skipping CSV log path test: the temporary filesystem disallows quoted filenames.'
  exit 0
fi
"$goaccess" --no-global-config --no-progress --log-format=COMBINED -o report.csv "$logfile"

if ! grep -Fq '"virtual ""blue"", access.log","log_path"' report.csv; then
  printf '%s\n' 'Expected CSV-escaped quotes in the log_path field.' >&2
  grep -F '"log_path"' report.csv >&2
  exit 1
fi
