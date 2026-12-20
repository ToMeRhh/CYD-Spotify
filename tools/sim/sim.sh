#!/usr/bin/env bash
# tools/sim/sim.sh render  - build, then draw the Now Playing scenarios to tools/sim/out/*.png
# tools/sim/sim.sh test    - build, then run the title-fit and clock-format tests
# tools/sim/sim.sh shots   - build, then draw the README screenshots to tools/sim/out/shot_*.png
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
tools/sim/build.sh
case "${1:-render}" in
  render) tools/sim/build/render ;;
  test) tools/sim/build/title_fit_test && tools/sim/build/clock_format_test ;;
  shots) tools/sim/build/shots ;;
  *) echo "usage: $0 [render|test|shots]" >&2; exit 2 ;;
esac
