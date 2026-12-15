#!/usr/bin/env bash
# tools/sim/sim.sh render  - build, then draw the Now Playing scenarios to tools/sim/out/*.png
# tools/sim/sim.sh test    - build, then run the title-fit tests
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
tools/sim/build.sh
case "${1:-render}" in
  render) tools/sim/build/render ;;
  test) tools/sim/build/title_fit_test ;;
  *) echo "usage: $0 [render|test]" >&2; exit 2 ;;
esac
