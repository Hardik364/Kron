#!/usr/bin/env bash
# Run one command in every Rust workspace in the repo, and fail if any of them fails.
# Every workspace runs even after a failure, so one CI run shows all the problems.
#
#   bash .github/scripts/each-workspace.sh cargo clippy --workspace --all-targets -- -D warnings
#
# Set WORKSPACES to run in only some of them.
set -uo pipefail

read -r -a workspaces <<< "${WORKSPACES:-kron-core kron-nano kron-standard}"
status=0

for ws in "${workspaces[@]}"; do
  echo "::group::${ws}: $*"
  if ! (cd "$ws" && "$@"); then
    echo "::error title=${ws}::'$*' failed in ${ws}"
    status=1
  fi
  echo "::endgroup::"
done

exit "$status"
