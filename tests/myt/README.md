# MYT tests

MYT Core inherits Monero's test suites (`tests/unit_tests`, `tests/core_tests`, ...). This
folder holds the tests that are specific to MYT and the scripts CI uses.

| File | What it checks |
|---|---|
| `regtest_smoke.py` | One release on a private regtest chain: mining, a transfer, reserve/spend/tx proofs (tampered and wrong-message proofs rejected), `sweep_all`, and a wallet whose start height lies above the chain |
| `mixed_network.py` | An earlier release and a new build side by side: blocks, transactions, built-in miners, reorgs and reserve proofs in both directions |
| `run_unit_tests.sh` | Runs `unit_tests` without the tests that fail for known reasons (listed with the reason in the script) |
| `check_consensus_files.sh` | Lists consensus-relevant files changed since a given commit, for review |

All Python scripts need only Python 3 and start their own `mytd` and `myt-wallet-rpc`
processes in a temporary directory. They stop them again at the end.

## Before every release

Nodes and miners that do not update must keep working. Run both network tests with the
binaries of the previous release (downloaded from GitHub and checked against its signed
`SHA256SUMS.txt`) and the new build:

```bash
NEW=build/release/bin            # or build/Linux/<branch>/release/bin
OLD=<folder with mytd and myt-wallet-rpc of the previous release>
python3 tests/myt/regtest_smoke.py "$NEW" "$OLD"
python3 tests/myt/mixed_network.py "$OLD" "$NEW"
tests/myt/check_consensus_files.sh <tag of the previous release>
```

`regtest_smoke.py` must end with `SMOKE OK`, `mixed_network.py` with `MIXED NETWORK OK`.
Every file `check_consensus_files.sh` lists must be reviewed for its effect on consensus.

Ports: `regtest_smoke.py` uses 48080-48085, `mixed_network.py` uses 48080-48083 and
58080-58083. Run the scripts one after the other, and not while `unit_tests` runs (some unit
tests bind local ports as well).

## Unit tests

```bash
tests/myt/run_unit_tests.sh build/release
```

Many inherited unit tests check Monero's own parameters (address prefixes, block rewards,
the genesis block) and therefore fail on MYT by design. `run_unit_tests.sh` skips exactly
those, each with its reason. A test that starts failing because of a change is a bug in the
change: fix the change, do not add the test to the list.

## Core tests

`gen_checkpoint_rollback` (in `tests/core_tests/checkpoint_rollback.cpp`) checks that a local
chain conflicting with an enforced checkpoint is rolled back without an exception, also when
later checkpoints lie above the new top of the chain:

```bash
build/release/tests/core_tests/core_tests --generate_and_play_test_data --filter='gen_checkpoint_rollback*'
```

## Mainnet checkpoints

`utils/myt-checkpoints.sh` prints `ADD_CHECKPOINT2` lines from a fully synced node. Run it on
two independent nodes and only use the output if both are identical.
