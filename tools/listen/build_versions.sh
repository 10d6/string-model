#!/usr/bin/env bash
# The builds 13.2b's listening test compares with today's (docs/EVALUATION.md "Attacks and sustains
# by ear"; make_test.py --preset attacks):
#   build-old/stringmodel_render   the synth just before Phase 12.4 (main at #94, 8228d15): the friction,
#                                  the tuning allowances, the swell and the radiation targets 12.4 refitted
#   build-cand/stringmodel_render  today's synth with the compromise friction (-DSM_FRICTION_CANDIDATE=ON)
# Run from the repository's top folder, after the usual build (build/). A few minutes the first time.
set -euo pipefail
OLD=8228d150b3275d55b9505fa21549b7c986ab37ef
cd "$(git rev-parse --show-toplevel)"

if [ ! -d build-old/src ]; then
  git cat-file -e "$OLD^{commit}" 2>/dev/null || git fetch --depth 1 origin "$OLD"
  git worktree add --detach build-old/src "$OLD"
  git -C build-old/src submodule update --init --depth 1
fi
cmake -S build-old/src -B build-old/out -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build-old/out --target stringmodel_render
ln -sf out/stringmodel_render build-old/stringmodel_render

cmake -S . -B build-cand -G Ninja -DCMAKE_BUILD_TYPE=Release -DSM_FRICTION_CANDIDATE=ON >/dev/null
cmake --build build-cand --target stringmodel_render
echo "built build-old/stringmodel_render and build-cand/stringmodel_render"
