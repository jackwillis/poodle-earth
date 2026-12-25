#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# Judges the returned logs of kit @REV@. Replay completeness and the names budget are separate
# results; the owner's visual answers are not read here. Exit status: 0 only if every replay is
# complete and the budget has a verdict, which may be FAIL.
cd "$(dirname "$0")" || exit 2
bad=0
for run in 1-smoke 2-held 3-names; do
  n=${run%%-*}
  if [ ! -f "returned/$n.jsonl" ]; then echo "run $n replay: no log returned"; bad=1; continue; fi
  if python3 host/classic_timing_report.py "returned/$n.jsonl" --revision @REV@ \
    --trace "src/$run.txt" --last >"returned/$n-report.md"
  then echo "run $n replay: complete"
  else echo "run $n replay: INCONCLUSIVE, see returned/$n-report.md"; bad=1; fi
done
if [ -f returned/3.jsonl ]; then
  python3 host/classic_names_cost.py returned/3.jsonl --revision @REV@ --trace src/3-names.txt \
    >returned/3-names-cost.md
  case $? in
  0) v=pass ;;
  1) v=FAIL ;;
  3) v=INCONCLUSIVE; bad=1 ;;
  *) v="could not be judged"; bad=1 ;;
  esac
  echo "run 3 names budget: $v, see returned/3-names-cost.md"
fi
(cd returned && sha256sum -- *) >returned-SHA256SUMS
exit $bad
