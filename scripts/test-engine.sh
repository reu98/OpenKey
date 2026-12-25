#!/usr/bin/env bash
# Build and run the engine checks with ASan and UBSan. Arguments: an optional group name.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$(mktemp -d "${TMPDIR:-/tmp}/openkey-test.XXXXXX")"
trap 'rm -rf "$BUILD_DIR"' EXIT

clang++ -std=gnu++14 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
  -I"$ROOT/engine" "$ROOT/tests/engine_test.cpp" "$ROOT"/engine/*.cpp -o "$BUILD_DIR/engine_test"
"$BUILD_DIR/engine_test" "$@"
