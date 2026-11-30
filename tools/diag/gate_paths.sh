#!/bin/bash
# gate_paths.sh - tools/paths.sh, the one definition of where development
# files live, with throwaway settings files: defaults, settings file,
# environment before file, a file that is data and never code, and a child
# process whose HOME points elsewhere (run-gates.sh starts every gate so).
#   usage: tools/diag/gate_paths.sh [workdir]
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
H="$ROOT/tools/paths.sh"
T="${1:-${W:-/usr/local/src/CLAUDE_TMP/TTCut-ng/paths-gate}}/paths t"   # the space is deliberate
P=0; F=0
ok()  { echo "PASS: $1"; P=$((P+1)); }
bad() { echo "FAIL: $1"; F=$((F+1)); }
rm -rf "${T:?}"; mkdir -p "$T/home/.config" "$T/elsewhere"
CONF="$T/home/.config/ttcut-ng-dev.env"

# paths [VAR=value ...] - the printed values in a clean environment
paths() { env -i PATH="$PATH" HOME="$T/home" "$@" bash "$H" --print 2>&1; }
# has <text> <line> - the text holds exactly this line
has() { printf '%s\n' "$1" | grep -qxF -- "$2"; }
all() { # what, text, expected lines...
  local what=$1 text=$2 l; shift 2
  for l in "$@"; do has "$text" "$l" || { bad "$what: missing '$l' in: $text"; return; }; done
  ok "$what"
}

rm -f "$CONF"
all "no settings file: places inside and beside the repository" "$(paths)" \
  "TTCUT_WORK=" "TTCUT_FIXTURES=" "TTCUT_FIXTURES_NAS=" "TTCUT_EVIDENCE=" \
  "TTCUT_VIDEOS=$ROOT/tools/test-videos/cache" "TTCUT_SAMPLES=$ROOT/tools/testdata" \
  "TTCUT_PACKAGE_DIR=$(dirname "$ROOT")" "TTCUT_DIAG_BIN=$ROOT/build/diag"

printf '%s\n' '# a comment' '' 'TTCUT_WORK=/x/work' 'TTCUT_FIXTURES=/x/fix' \
  'TTCUT_FIXTURES_NAS=/n/fix' 'TTCUT_EVIDENCE=/n/ev' > "$CONF"
all "settings file" "$(paths)" "TTCUT_WORK=/x/work" "TTCUT_FIXTURES=/x/fix" \
  "TTCUT_FIXTURES_NAS=/n/fix" "TTCUT_EVIDENCE=/n/ev" "TTCUT_VIDEOS=/x/fix/videos" \
  "TTCUT_SAMPLES=/x/fix/samples" "TTCUT_PACKAGE_DIR=/x/work/package" "TTCUT_DEV_ENV=$CONF"
all "environment wins, also when empty" "$(paths TTCUT_WORK=/y TTCUT_FIXTURES_NAS=)" \
  "TTCUT_WORK=/y" "TTCUT_FIXTURES_NAS=" "TTCUT_PACKAGE_DIR=/y/package" "TTCUT_FIXTURES=/x/fix"

# The child case: what run-gates.sh does to every gate. Without the export the
# child would silently fall back to the places inside the repository.
# shellcheck disable=SC2016   # for the inner bash
o=$(env -i PATH="$PATH" HOME="$T/home" bash -c '. "$1"; env -u TTCUT_DEV_ENV HOME="$2" bash "$1" --print' _ "$H" "$T/elsewhere" 2>&1)
all "child with another HOME sees the parent's values" "$o" "TTCUT_WORK=/x/work" \
  "TTCUT_VIDEOS=/x/fix/videos" "TTCUT_PACKAGE_DIR=/x/work/package"
all "the file is named by TTCUT_DEV_ENV" "$(paths HOME="$T/elsewhere" TTCUT_DEV_ENV="$CONF")" "TTCUT_WORK=/x/work"
o=$(paths TTCUT_FIXTURES="/m/a b")
all "paths with a space" "$o" "TTCUT_VIDEOS=/m/a b/videos" "TTCUT_SAMPLES=/m/a b/samples"

# shellcheck disable=SC2016   # the $( ) must reach the file unexpanded
printf '%s\n' 'EVIL=$(touch "'"$T"'/pwned")' 'TTCUT_WORK=$(touch "'"$T"'/pwned2")' 'PATH=/nowhere' > "$CONF"
o=$(paths)
{ [ ! -e "$T/pwned" ] && [ ! -e "$T/pwned2" ] && ! printf '%s\n' "$o" | grep -q EVIL && [[ "$o" == *'TTCUT_WORK=$(touch '* ]]; } \
  && ok "the settings file is data: no command runs, unknown keys are ignored" || bad "settings file as code: $o"

# No script may start a diagnostic program from the source tree: CMake writes
# them to build/diag, and a binary left over in tools/diag would run unnoticed.
o=$(cd "$ROOT" && grep -nE '(\$D|\$\{D\}|\$ROOT/tools/diag|^ *\.)/(test|probe|bench|repro|dump)_[a-z0-9_]+(["[:space:]]|$)|b="\$D/\$1"' \
      build-package.sh tools/*.sh tools/diag/*.sh | grep -vE '^[^:]+:[0-9]+: *#')
[ -z "$o" ] && ok "no diagnostic program is started from the source tree" \
  || bad "started from the source tree: $(printf '%s\n' "$o" | wc -l) places, first: $(printf '%s\n' "$o" | head -1)"

# The places of test videos and samples are named in paths.sh only.
o=$(cd "$ROOT" && git grep -nE 'tools/(testdata|test-videos/cache)|SCRIPT_?DIR/(testdata|cache)' -- tools gui data common avstream extern CMakeLists.txt \
      ':!tools/paths.sh' ':!tools/diag/gate_paths.sh' ':!*.md')
[ -z "$o" ] && ok "no hard-coded place of test videos or samples" \
  || bad "hard-coded fixture place: $(printf '%s\n' "$o" | wc -l) times, first: $(printf '%s\n' "$o" | head -1)"

# A program that names the main tree runs that tree's scripts from a worktree.
# TTCUT_SOURCE_DIR (tools/diag/CMakeLists.txt) is the tree it was built from.
o=$(cd "$ROOT" && git grep -nF '/usr/local/src/TTCut-ng/' -- 'tools/diag/*.cpp' 'tools/diag/*.h')
[ -z "$o" ] && ok "no diagnostic program names one fixed source tree" \
  || bad "fixed source tree: $(printf '%s\n' "$o" | wc -l) times, first: $(printf '%s\n' "$o" | head -1)"
# A gate runs ttcut-screenshots.sh, which publishes to the NAS: not from a gate.
# The line that starts the gates is run here with a printing stand-in.
l=$(sed -n '/^  env -u LANGUAGE W=/p' "$ROOT/tools/diag/run-gates.sh")
# shellcheck disable=SC2016   # for the inner bash
o=$(W="$T" TTCUT_FIXTURES_NAS=/n/fix bash -c "${l%\\} bash -c 'echo \"[\${TTCUT_FIXTURES_NAS-unset}]\"'" 2>&1)
[ "$o" = "[]" ] && ok "a gate sees an empty TTCUT_FIXTURES_NAS" || bad "gate environment: $o"
# Evidence waiting to be copied is named at the end of a gate run. What runs
# here is the function and the closing part of run-gates.sh, with stand-ins.
fn=$(sed -n '/^evidence_note() {/,/^}/p' "$ROOT/tools/diag/run-gates.sh")
ending=$(sed -n '/^echo "---- /,$p' "$ROOT/tools/diag/run-gates.sh")
# closing <fail> <skip> - what a run with these counts prints at its end
closing() { bash -c "set -u; pass=0; fail=$1; skip=$2; RUN=x; build_note=b; load_start=l; load_note() { echo load; }; $fn"$'\n'"$ending" 2>&1; }
mkdir -p "$T/ew/evidence-pending/a b" "$T/ew2/evidence-pending" "$T/ew4" "$T/ew5/evidence-pending/x"
echo x > "$T/ew/evidence-pending/c"; echo y > "$T/ew/evidence-pending/a b/d"; ln -s "$T/ew/evidence-pending" "$T/ew4/evidence-pending"
w='' ; for c in "0 0 0" "1 0 1" "0 1 2"; do
  read -r f s want <<< "$c"; o=$(TTCUT_WORK="$T/ew" closing "$f" "$s"); rc=$?
  { [ $rc = "$want" ] && [ "$(grep -c '^evidence:' <<< "$o")" = 1 ] && [[ "$o" == *"evidence: 2 in $T/ew/evidence-pending "* ]]; } || w="$w [$c: rc $rc, $o]"
done
for d in ew2 ew3; do o=$(TTCUT_WORK="$T/$d" closing 0 0); rc=$?; { [ $rc = 0 ] && [[ "$o" != *evidence* ]]; } || w="$w [$d: rc $rc, $o]"; done
[ -z "$w" ] && ok "pending evidence is reported, empty folder is silent" || bad "pending evidence:$w"
o=$(TTCUT_WORK="$T/ew4" closing 0 0); [[ "$o" == *"evidence: 2 in"* ]] && ok "pending evidence behind a link" || bad "pending evidence behind a link: $o"
chmod a-r "$T/ew5/evidence-pending"; o=$(TTCUT_WORK="$T/ew5" closing 0 0); chmod u+r "$T/ew5/evidence-pending"
[[ "$o" == *"evidence: cannot read"* ]] && ok "an unreadable evidence folder is reported" || bad "unreadable evidence folder: $o"
# make_test_video.sh and ttcut-screenshots.sh run under set -e
o=$(env -i PATH="$PATH" HOME="$T/home" TTCUT_FIXTURES="$T/fx" TTCUT_FIXTURES_NAS=/proc/nonexistent bash -c 'set -euo pipefail; . "$1"; mkdir -p "$TTCUT_FIXTURES"; echo a > "$TTCUT_FIXTURES/a"; fixtures_sync; fixtures_pending; fixtures_publish; echo end; TTCUT_FIXTURES=/proc/no/f; fixtures_sync; fixtures_publish; echo end2' _ "$ROOT/tools/diag/fixtures.sh" 2>&1); rc=$?
[ $rc = 0 ] && [[ "$o" == *end*end2* ]] && ok "the fixture functions survive set -e" || bad "fixtures under set -e (rc $rc): $o"
mkdir -p "$T/fx2/ro"; chmod a-w "$T/fx2/ro"
o=$(env -i PATH="$PATH" HOME="$T/home" TTCUT_FIXTURES="$T/fx" TTCUT_FIXTURES_NAS="$T/fx2/ro" bash -c 'set -euo pipefail; . "$1"; fixtures_publish; echo end' _ "$ROOT/tools/diag/fixtures.sh" 2>&1); rc=$?
chmod u+w "$T/fx2/ro"
[ $rc = 0 ] && [[ "$o" == *"copying to the NAS failed"*end* ]] && ok "a failed publish is reported, not fatal" || bad "publish failure (rc $rc): $o"

# ---- tools/dev-links.sh, in a throwaway tree --------------------------------
tree() { rm -rf "$T/src" "$T/work" "$T/home/.ttcut-ng"; mkdir -p "$T/src/tools" "$T/src/docs" "$T/src/cmake"
         cp "$H" "$T/src/tools/"; cp "$ROOT/tools/dev-links.sh" "$T/src/tools/" 2>/dev/null
         cp "$ROOT/cmake/PathGuard.cmake" "$T/src/cmake/" 2>/dev/null; rm -f "$CONF"; }
links() { env -i PATH="$PATH" HOME="$T/home" "$@" bash "$T/src/tools/dev-links.sh" 2>&1; }
tree; o=$(links); rc=$?
[ $rc = 0 ] && [ ! -e "$T/src/build" ] && [ ! -L "$T/src/build" ] && [[ "$o" == *"TTCUT_WORK is not set"* ]] \
  && ok "links: without TTCUT_WORK nothing is created" || bad "links without TTCUT_WORK (rc $rc): $o"
o=$(links TTCUT_WORK="$T/work"); rc=$?
[ $rc = 0 ] && [ "$(readlink "$T/src/build")" = "$T/work/build-src" ] && [ -d "$T/work/build-src" ] \
  && ok "links: build is a link below TTCUT_WORK" || bad "links build (rc $rc): $o"
echo keep > "$T/src/build/file"; o=$(links TTCUT_WORK="$T/work"); rc=$?
[ $rc = 0 ] && [ -s "$T/work/build-src/file" ] && [ ! -e "$T/work/build-src/build-src" ] \
  && ok "links: a second run changes nothing" || bad "links twice (rc $rc): $o"
rm -rf "$T/work/build-src"; links TTCUT_WORK="$T/work" > /dev/null
[ -d "$T/work/build-src" ] && ok "links: an emptied work directory is recreated" || bad "links: target not recreated"
tree; mkdir "$T/src/build"; echo mine > "$T/src/build/file"; o=$(links TTCUT_WORK="$T/work"); rc=$?
[ $rc = 1 ] && [ "$(cat "$T/src/build/file")" = mine ] && [ ! -L "$T/src/build" ] && [[ "$o" == *"build"*"in the way"* ]] \
  && ok "links: a real build directory is refused and untouched" || bad "links real directory (rc $rc): $o"
tree; ln -s /elsewhere "$T/src/build"; o=$(links TTCUT_WORK="$T/work"); rc=$?
[ $rc = 1 ] && [ "$(readlink "$T/src/build")" = /elsewhere ] && ok "links: a link to another place is refused" || bad "links other link (rc $rc): $o"
tree; mkdir -p "$T/src/docs/plans"; o=$(links TTCUT_WORK="$T/work"); rc=$?
[ $rc = 0 ] && [ ! -L "$T/src/docs/superpowers" ] && [ -d "$T/src/docs/plans" ] \
  && ok "links: docs stay as they are while ~/.ttcut-ng is missing" || bad "links docs early (rc $rc): $o"
tree; mkdir -p "$T/home/.ttcut-ng/docs/superpowers" "$T/home/.ttcut-ng/docs/plans"; o=$(links TTCUT_WORK="$T/work"); rc=$?
[ $rc = 0 ] && [ "$(readlink "$T/src/docs/superpowers")" = "$T/home/.ttcut-ng/docs/superpowers" ] \
  && [ "$(readlink "$T/src/docs/plans")" = "$T/home/.ttcut-ng/docs/plans" ] \
  && ok "links: docs are linked when their target exists" || bad "links docs (rc $rc): $o"

# ---- the guard in CMake -----------------------------------------------------
# rm -rf build removes only the link; the next configure would silently make a
# real directory inside the source tree.
tree; printf 'cmake_minimum_required(VERSION 3.16)\nproject(t NONE)\ninclude(cmake/PathGuard.cmake)\nmessage(STATUS "SAMPLES=${TTCUT_SAMPLES}")\n' > "$T/src/CMakeLists.txt"
conf() { env -i PATH="$PATH" HOME="$T/home" "$@" cmake -G Ninja -S "$T/src" -B "$B" 2>&1; }
B="$T/src/b0"; o=$(conf); rc=$?
[ $rc = 0 ] && [[ "$o" == *"SAMPLES=$T/src/tools/testdata"* ]] && ok "guard: inactive without TTCUT_WORK, places known to CMake" || bad "guard inactive (rc $rc): $o"
B="$T/work/build-x"; mkdir -p "$B"; o=$(conf TTCUT_WORK="$T/work"); rc=$?
[ $rc = 0 ] && ok "guard: a build directory below TTCUT_WORK configures" || bad "guard inside (rc $rc): $o"
B="$T/src/build"; o=$(conf TTCUT_WORK="$T/work"); rc=$?
[ $rc != 0 ] && [[ "$(printf '%s' "$o" | tr -s ' \n' ' ')" == *"is outside TTCUT_WORK"*"tools/dev-links.sh"* ]] && ok "guard: a real build directory in the tree is an error" || bad "guard outside (rc $rc): $o"
rm -rf "$B"; B="$T/work2/b"; o=$(conf TTCUT_WORK="$T/work"); rc=$?
[ $rc != 0 ] && [[ "$o" == *"outside TTCUT_WORK"* ]] && ok "guard: work2 is not below work" || bad "guard prefix (rc $rc): $o"
rm -rf "$T/src/build"; links TTCUT_WORK="$T/work" > /dev/null; B="$T/src/build"; o=$(conf TTCUT_WORK="$T/work"); rc=$?
[ $rc = 0 ] && [ -e "$T/work/build-src/build.ninja" ] && ok "guard: the link passes" || bad "guard link (rc $rc): $o"
ln -s "$T/work" "$T/worklink"; rm -rf "$T/src/build"; links TTCUT_WORK="$T/worklink" > /dev/null; o=$(conf TTCUT_WORK="$T/worklink"); rc=$?
[ $rc = 0 ] && ok "guard: TTCUT_WORK itself behind a link passes" || bad "guard linked work (rc $rc): $o"

# ---- build-package.sh, its assignment block and its rsync command -----------
PKG="$ROOT/build-package.sh"
blk=$(sed -n '/^SOURCE_DIR=/,/^DISTRO=/{/^DISTRO=/d;p}' "$PKG")
tree
# shellcheck disable=SC2016   # for the inner bash
pkgdir() { env -i PATH="$PATH" HOME="$T/home" "$@" bash -c "$blk"$'\n''echo "$BUILD_BASE_DIR"; env | grep ^TTCUT_WORK=' "$T/src/build-package.sh" 2>&1; }
o=$(pkgdir TTCUT_WORK="$T/work")
[ "$(head -1 <<<"$o")" = "$T/work/package" ] && [ -d "$T/work/package" ] && has "$o" "TTCUT_WORK=$T/work" \
  && ok "package: built below TTCUT_WORK, which the CMake guard inside it inherits" || bad "package directory: $o"
o=$(pkgdir); [ "$(head -1 <<<"$o")" = "$T" ] && ok "package: without TTCUT_WORK beside the source tree" || bad "package directory default: $o"
# A link is a file to rsync: an exclude ending in a slash does not match it.
cmd=$(sed -n '/^rsync -a /,/"\$BUILD_DIR\/"$/p' "$PKG")
tree; mkdir -p "$T/out" "$T/src/tools/diag" "$T/src/tools/test-videos" "$T/src/build-x" "$T/elsewhere/d"; echo s > "$T/src/tools/diag/test_a.cpp"
for l in build build-deb build-asan tools/testdata tools/test-videos/cache; do ln -s "$T/elsewhere/d" "$T/src/$l"; done
SOURCE_DIR="$T/src" BUILD_DIR="$T/out" bash -c "$cmd"
o=$(find "$T/out" -type l)
[ -n "$cmd" ] && [ -z "$o" ] && [ -e "$T/out/tools/diag/test_a.cpp" ] && [ -d "$T/out/build-x" ] && [ -e "$T/out/cmake/PathGuard.cmake" ] \
  && ok "package: no link to generated files or test data is copied" || bad "package copy: $o"
rm -rf "$T/out"
for l in build tools/testdata tools/test-videos/cache; do rm "$T/src/$l"; mkdir -p "$T/src/$l"; echo x > "$T/src/$l/f"; done
mkdir "$T/out"; SOURCE_DIR="$T/src" BUILD_DIR="$T/out" bash -c "$cmd"; o=$(find "$T/out" -name f)
[ -z "$o" ] && ok "package: the same as real directories is not copied either" || bad "package copy of real directories: $o"

rm -rf "${T:?}"
echo "RESULT: $P passed, $F failed"; [ "$F" = 0 ]
