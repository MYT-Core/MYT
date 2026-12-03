#!/usr/bin/env bash
# Prints MYT mainnet checkpoint lines (ADD_CHECKPOINT2) from a fully synced local node.
# Usage: ./myt-checkpoints.sh [rpc_url] [step]
#   rpc_url defaults to http://127.0.0.1:39081, step defaults to 10000.
# Only blocks at least 2,000 below the tip are emitted, so a short reorg can never
# invalidate a checkpoint.
set -euo pipefail
RPC="${1:-http://127.0.0.1:39081}"
STEP="${2:-10000}"
SAFETY=2000

rpc() {
  curl -fsS --max-time 30 "$RPC/json_rpc" -H 'Content-Type: application/json' \
    -d "{\"jsonrpc\":\"2.0\",\"id\":\"0\",\"method\":\"$1\",\"params\":$2}"
}

HEIGHT=$(rpc get_info '{}' | python3 -c 'import json,sys; r=json.load(sys.stdin)["result"]; print(r["height"])')
TOP=$(( (HEIGHT - SAFETY) / STEP * STEP ))
echo "// MYT mainnet checkpoints, node height ${HEIGHT}, generated $(date -u +%Y-%m-%dT%H:%MZ)" >&2

for (( h=STEP; h<=TOP; h+=STEP )); do
  rpc get_block_header_by_height "{\"height\":$h}" | python3 -c '
import json, sys
r = json.load(sys.stdin)["result"]["block_header"]
print("      ADD_CHECKPOINT2(%d, \"%s\", \"%s\");" % (r["height"], r["hash"], r["wide_cumulative_difficulty"]))
'
done
