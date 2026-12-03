#!/usr/bin/env bash
# Lists consensus-relevant files that differ between <base> and HEAD.
# Usage: tests/myt/check_consensus_files.sh <base-commit-or-tag>
# A change to one of these files is not wrong by itself (security fixes and new checkpoints
# touch some of them), but every such change must be reviewed for its effect on consensus:
# nodes that do not update must keep accepting the blocks and transactions of updated nodes,
# and the other way round. The script never fails; it prints warnings for GitHub Actions.
set -euo pipefail
BASE="${1:?usage: $0 <base>}"
PATTERNS=(
  'src/cryptonote_config.h'
  'src/hardforks/'
  'src/checkpoints/checkpoints.cpp'
  'src/crypto/'
  'src/ringct/'
  'src/cryptonote_basic/'
  'src/cryptonote_core/blockchain.cpp'
  'src/cryptonote_core/cryptonote_tx_utils.cpp'
  'src/cryptonote_core/tx_verification_utils.cpp'
  'src/cryptonote_core/tx_pool.cpp'
  'src/blockchain_db/'
  'external/randomx'
)
CHANGED="$(git diff --name-only "${BASE}" HEAD -- "${PATTERNS[@]}")"
if [[ -z "${CHANGED}" ]]; then
  echo "No consensus-relevant files changed since ${BASE}."
  exit 0
fi
echo "Consensus-relevant files changed since ${BASE} (review each for consensus effects):"
while IFS= read -r f; do
  echo "  ${f}"
  if [[ -n "${GITHUB_ACTIONS:-}" ]]; then
    echo "::warning file=${f}::Consensus-relevant file changed. Review that nodes which do not update keep accepting blocks and transactions of updated nodes, and the other way round."
  fi
done <<< "${CHANGED}"
if [[ -n "${GITHUB_STEP_SUMMARY:-}" ]]; then
  { echo "### Consensus-relevant files changed"; echo; echo '```'; echo "${CHANGED}"; echo '```'; } >> "${GITHUB_STEP_SUMMARY}"
fi
