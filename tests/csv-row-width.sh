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

agent='Mozilla/5.0 (X11; Linux x86_64; rv:128.0) Gecko/20100101 Firefox/128.0'
for second in 38 39 40; do
  printf '%s\n' "192.0.2.10 - - [01/Jul/2013:06:20:$second -0500] \"GET / HTTP/1.1\" 200 1 \"-\" \"$agent\""
done > access.log
"$goaccess" --no-global-config --no-progress --log-format=COMBINED -o report.csv access.log

# None of the fields has a comma of its own, so they can be counted as such.
if [ "$(awk -F, '{ print NF }' report.csv | sort -u | wc -l)" -ne 1 ]; then
  printf '%s\n' 'Expected the same number of fields in every CSV row.' >&2
  cat report.csv >&2
  exit 1
fi

if ! grep -Fq '"0","0","browsers","3","100.00%",' report.csv; then
  printf '%s\n' 'Expected the hits right after the panel name in nested CSV rows.' >&2
  grep -F '"browsers"' report.csv >&2
  exit 1
fi
