# shellcheck shell=bash
# The one definition of where development files live. Source it, or run
#   bash tools/paths.sh --print
# for KEY=VALUE lines (CMake does). It creates nothing.
#
# Four base places, each taken from the environment when set there (also when
# set to nothing), else from the settings file, else empty:
#   TTCUT_WORK          build trees, packages: may be deleted at any time
#   TTCUT_FIXTURES      test videos and samples, working copy
#   TTCUT_FIXTURES_NAS  their original
#   TTCUT_EVIDENCE      proof that must not be lost
# Settings file: $TTCUT_DEV_ENV, default ~/.config/ttcut-ng-dev.env, KEY=VALUE
# lines. It lies outside the repository so every worktree finds it, and it is
# read as data, not sourced. Without it everything stays inside the repository
# (packages: beside it).
#
# Everything is exported: run-gates.sh starts each gate with a HOME of its own,
# where no settings file is found, so a gate must inherit these values.
# The derived places are always computed, never inherited: a value exported by
# one worktree must not lead a script of another to the wrong binaries.
_ttcut_repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export TTCUT_DEV_ENV="${TTCUT_DEV_ENV:-${HOME:-}/.config/ttcut-ng-dev.env}"

_ttcut_load() {
  local line key
  for key in TTCUT_WORK TTCUT_FIXTURES TTCUT_FIXTURES_NAS TTCUT_EVIDENCE; do
    if [ -z "${!key+x}" ]; then
      printf -v "$key" '%s' ''
      if [ -r "$TTCUT_DEV_ENV" ]; then
        while IFS= read -r line || [ -n "$line" ]; do
          case "$line" in "$key="*) printf -v "$key" '%s' "${line#*=}" ;; esac
        done < "$TTCUT_DEV_ENV"
      fi
    fi
    export "${key?}"
  done
}
_ttcut_load

export TTCUT_VIDEOS="$_ttcut_repo/tools/test-videos/cache"
export TTCUT_SAMPLES="$_ttcut_repo/tools/testdata"
if [ -n "$TTCUT_FIXTURES" ]; then
  TTCUT_VIDEOS="$TTCUT_FIXTURES/videos"
  TTCUT_SAMPLES="$TTCUT_FIXTURES/samples"
fi
export TTCUT_PACKAGE_DIR="${_ttcut_repo%/*}"
[ -n "$TTCUT_WORK" ] && TTCUT_PACKAGE_DIR="$TTCUT_WORK/package"
export TTCUT_DIAG_BIN="$_ttcut_repo/build/diag"

if [ "${BASH_SOURCE[0]}" = "$0" ] && [ "${1:-}" = --print ]; then
  for _ttcut_key in TTCUT_WORK TTCUT_FIXTURES TTCUT_FIXTURES_NAS TTCUT_EVIDENCE \
                    TTCUT_VIDEOS TTCUT_SAMPLES TTCUT_PACKAGE_DIR TTCUT_DIAG_BIN TTCUT_DEV_ENV; do
    printf '%s=%s\n' "$_ttcut_key" "${!_ttcut_key}"
  done
fi
unset -f _ttcut_load
unset _ttcut_repo _ttcut_key
