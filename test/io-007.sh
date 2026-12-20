#!/bin/sh
# Descriptions starting with ">" must not be taken for note references.

. "${TEST_INIT:-./test-init.sh}"

if [ "$1" = 'actual' ]; then
  tmpdir=$(mktemp -d)
  cp "$DATA_DIR/conf" "$tmpdir" || exit 1
  printf '12/20/2026 [1] >First\n12/21/2026 [1] > Second\n' >"$tmpdir/apts"
  printf '12/21/2026 [1] {1D} >Weekly sync\n' >>"$tmpdir/apts"
  printf '[1] >First\n[2] > Second\n[3] >Call the dentist\n' >"$tmpdir/todo"
  printf '[4]>%s Todo with note\n' 0123456789abcdef0123456789abcdef01234567 \
    >>"$tmpdir/todo"
  "$CALCURSE" --read-only -D "$tmpdir" -Q --from=12/20/2026 --days=2
  rm -rf "$tmpdir" || exit 1
elif [ "$1" = 'expected' ]; then
  cat <<EOD
to do:
1. >First
2. > Second
3. >Call the dentist
4. Todo with note

12/20/26:
 * >First

12/21/26:
 * > Second
 * >Weekly sync
EOD
else
  ./run-test "$0"
fi
