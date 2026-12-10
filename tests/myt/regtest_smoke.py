"""Regtest smoke test for MYT Core.

Usage:  python3 regtest_smoke.py <bin-dir> [<previous-release-bin-dir>]

<bin-dir> must contain mytd and myt-wallet-rpc. The script starts its own offline regtest
node (ports 48080-48082) and wallet RPC servers (48083-48085) in a temporary directory and
stops them at the end. Checks: mining to a wallet, a transfer, reserve/spend/tx proofs
(including tampered and wrong-message proofs), sweep_all, and a wallet whose start height
lies above the chain (as created offline by MYT Core 1.0.3) still finds its funds and keeps
the repaired start height when it is opened again (with and without funds).

With <previous-release-bin-dir> (a myt-wallet-rpc of an earlier release) the script also
checks the upgrade path: the earlier release opens such a wallet first and skips every block,
then this build opens the same wallet file and must find the funds. A previous release that already
repairs the start height (1.1.2 and later) finds the funds itself; this build must then keep it as is.
"""
import json, os, shutil, subprocess, sys, tempfile, time, urllib.request

BIN = sys.argv[1]
PREV_BIN = sys.argv[2] if len(sys.argv) > 2 else None
WORK = tempfile.mkdtemp(prefix="myt-smoke-")
WALLETS = os.path.join(WORK, "wallets")
D, A, B, P = 48081, 48083, 48084, 48085
FAR_ABOVE_CHAIN = 6_500_000  # what MYT Core 1.0.3 estimated for wallets created offline
procs = []


def rpc(port, method, params=None, path="/json_rpc", timeout=600):
    body = {"jsonrpc": "2.0", "id": "0", "method": method, "params": params or {}} if path == "/json_rpc" else (params or {})
    req = urllib.request.Request(f"http://127.0.0.1:{port}{path}", json.dumps(body).encode(),
                                 {"Content-Type": "application/json"})
    r = json.load(urllib.request.urlopen(req, timeout=timeout))
    if path == "/json_rpc":
        if "error" in r:
            raise RuntimeError(f"{method}: {r['error']}")
        return r["result"]
    return r


def wait_for(port, method):
    for _ in range(240):
        try:
            rpc(port, method, timeout=5)
            return
        except Exception:
            time.sleep(0.5)
    raise RuntimeError(f"port {port} did not come up")


def start(args, port, probe):
    procs.append(subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    wait_for(port, probe)


def start_wallet(bin_dir, port):
    start([os.path.join(bin_dir, "myt-wallet-rpc"), "--daemon-address", f"127.0.0.1:{D}",
           "--rpc-bind-port", str(port), "--wallet-dir", WALLETS, "--disable-rpc-login",
           "--trusted-daemon", "--allow-mismatched-daemon-version", "--non-interactive",
           "--log-file", os.path.join(WORK, f"wallet-{port}.log")], port, "get_version")


def restore(port, name, seed, height):
    rpc(port, "restore_deterministic_wallet", {"filename": name, "seed": seed, "password": "",
                                               "restore_height": height, "language": "English"})


REPAIR_ATTR = "myt.refresh_height_repaired"
REPAIR_WARNING = "is above the daemon height"


def repair_warnings(port):
    """How often the wallet RPC on <port> has lowered a start height above the chain so far."""
    with open(os.path.join(WORK, f"wallet-{port}.log"), errors="replace") as f:
        return f.read().count(REPAIR_WARNING)


def attribute(port, key):
    try:
        return rpc(port, "get_attribute", {"key": key})["value"]
    except RuntimeError:
        return None


def check_repair_persisted(name, balance, repaired_here=True):
    """Wallet <name> (start height above the chain) is open on B and was refreshed once by this
    build. Its repaired start height must reach the keys file: reopening it must not lower the
    start height again (an empty wallet would otherwise be rescanned from 0 on every open).
    repaired_here=False: a previous release that already has the repair (1.1.2 and later) fixed the
    start height before; this build must then find nothing to repair."""
    if repaired_here:
        assert attribute(B, REPAIR_ATTR) == "1", f"{name}: repair not recorded in the wallet cache"
    else:
        assert attribute(B, REPAIR_ATTR) is None, f"{name}: repaired again although the previous release had repaired it"
    rpc(B, "close_wallet")
    before = repair_warnings(B)
    for i in (1, 2):
        rpc(B, "open_wallet", {"filename": name, "password": ""})
        assert attribute(B, REPAIR_ATTR) is None, f"{name}: repair flag still set after reopening"
        rpc(B, "refresh")
        got = rpc(B, "get_balance")["balance"]
        assert got == balance, f"{name}: balance {got} after reopening, expected {balance}"
        assert repair_warnings(B) == before, f"{name}: start height lowered again after reopening ({i})"
        rpc(B, "close_wallet")
    print(f"{name}: repaired start height kept in the keys file, reopened twice without a rescan")


def main():
    os.makedirs(WALLETS)
    start([os.path.join(BIN, "mytd"), "--regtest", "--offline", "--fixed-difficulty", "1",
           "--data-dir", os.path.join(WORK, "node"), "--p2p-bind-ip", "127.0.0.1",
           "--p2p-bind-port", "48080", "--rpc-bind-port", str(D), "--zmq-rpc-bind-port", "48082",
           "--no-igd", "--non-interactive", "--log-file", os.path.join(WORK, "mytd.log")], D, "get_info")
    start_wallet(BIN, A)
    start_wallet(BIN, B)

    rpc(A, "create_wallet", {"filename": "alice", "language": "English"})
    rpc(B, "create_wallet", {"filename": "bob", "language": "English"})
    addr_a = rpc(A, "get_address")["address"]
    addr_b = rpc(B, "get_address")["address"]
    print("mined to height", rpc(D, "generateblocks", {"amount_of_blocks": 80, "wallet_address": addr_a})["height"])
    rpc(A, "refresh")
    bal = rpc(A, "get_balance")
    print("alice balance", bal["balance"] / 1e9, "unlocked", bal["unlocked_balance"] / 1e9)
    assert bal["unlocked_balance"] > 0, "alice has no unlocked coins"

    tx = rpc(A, "transfer", {"destinations": [{"amount": 12_345_000_000, "address": addr_b}], "priority": 0})
    print("tx", tx["tx_hash"][:16], "fee", tx["fee"] / 1e9)
    rpc(D, "generateblocks", {"amount_of_blocks": 12, "wallet_address": addr_a})
    rpc(B, "refresh")
    bb = rpc(B, "get_balance")
    print("bob balance", bb["balance"] / 1e9, "unlocked", bb["unlocked_balance"] / 1e9)
    assert bb["unlocked_balance"] == 12_345_000_000, "bob did not receive"

    proof = rpc(B, "get_reserve_proof", {"all": True, "message": "smoke"})["signature"]
    chk = rpc(A, "check_reserve_proof", {"address": addr_b, "message": "smoke", "signature": proof})
    print("reserve proof good:", chk["good"], "total", chk["total"] / 1e9, "spent", chk["spent"] / 1e9)
    assert chk["good"] and chk["total"] == 12_345_000_000 and chk["spent"] == 0
    bad = proof[:-6] + ("1" if proof[-6] != "1" else "2") + proof[-5:]
    for label, msg, sig in (("tampered", "smoke", bad), ("wrong-message", "other", proof)):
        try:
            r = rpc(A, "check_reserve_proof", {"address": addr_b, "message": msg, "signature": sig})
            print(label, "proof good:", r["good"])
            assert not r["good"], f"{label} reserve proof accepted"
        except RuntimeError as e:
            print(label, "proof rejected:", str(e)[:90])

    sp = rpc(A, "get_spend_proof", {"txid": tx["tx_hash"], "message": "m"})["signature"]
    assert rpc(B, "check_spend_proof", {"txid": tx["tx_hash"], "message": "m", "signature": sp})["good"]
    txp = rpc(A, "get_tx_proof", {"txid": tx["tx_hash"], "address": addr_b, "message": "m"})["signature"]
    tp = rpc(B, "check_tx_proof", {"txid": tx["tx_hash"], "address": addr_b, "message": "m", "signature": txp})
    assert tp["good"] and tp["received"] == 12_345_000_000 and not tp["in_pool"]
    print("spend proof and tx proof good")

    # A wallet whose start height lies far above the chain must still find its funds.
    seed = rpc(B, "query_key", {"key_type": "mnemonic"})["key"]
    rpc(B, "close_wallet")
    restore(B, "carol", seed, FAR_ABOVE_CHAIN)
    rpc(B, "refresh")
    cb = rpc(B, "get_balance")["balance"]
    height = rpc(B, "get_height")["height"]
    print("wallet restored with start height", FAR_ABOVE_CHAIN, "balance", cb / 1e9, "wallet height", height)
    assert cb == 12_345_000_000, "wallet with a start height above the chain missed its funds"
    check_repair_persisted("carol", 12_345_000_000)

    # The same for a wallet without funds: before 1.1.2 it was rescanned from 0 on every open.
    rpc(B, "create_wallet", {"filename": "empty-src", "language": "English"})
    empty_seed = rpc(B, "query_key", {"key_type": "mnemonic"})["key"]
    rpc(B, "close_wallet")
    restore(B, "erin", empty_seed, FAR_ABOVE_CHAIN)
    rpc(B, "refresh")
    assert rpc(B, "get_balance")["balance"] == 0
    check_repair_persisted("erin", 0)

    if PREV_BIN:
        start_wallet(PREV_BIN, P)
        v = rpc(P, "get_version")["version"]
        print(f"previous release: wallet RPC version {v >> 16}.{v & 0xffff}")
        restore(P, "dave", seed, FAR_ABOVE_CHAIN)
        rpc(P, "refresh")
        old_balance = rpc(P, "get_balance")["balance"]
        print("previous release, start height", FAR_ABOVE_CHAIN, "balance", old_balance / 1e9)
        rpc(P, "close_wallet")
        rpc(B, "open_wallet", {"filename": "dave", "password": ""})
        rpc(B, "refresh")
        db = rpc(B, "get_balance")["balance"]
        print("same wallet file opened by this build, balance", db / 1e9)
        assert db == 12_345_000_000, "upgraded wallet did not find its funds"
        # releases before 1.1.2 skip every block (balance 0); 1.1.2 and later repair the start height themselves
        prev_repairs = old_balance == 12_345_000_000
        if prev_repairs:
            print("previous release already repairs the start height; this build must not repair again")
        check_repair_persisted("dave", 12_345_000_000, repaired_here=not prev_repairs)

        # an empty wallet created by the previous release, then opened by this build
        restore(P, "frank", empty_seed, FAR_ABOVE_CHAIN)
        rpc(P, "refresh")
        rpc(P, "close_wallet")
        rpc(B, "open_wallet", {"filename": "frank", "password": ""})
        rpc(B, "refresh")
        assert rpc(B, "get_balance")["balance"] == 0
        check_repair_persisted("frank", 0, repaired_here=not prev_repairs)

    rpc(B, "open_wallet", {"filename": "bob", "password": ""})
    sweep = rpc(B, "sweep_all", {"address": addr_a})
    print("bob sweep_all txs", len(sweep["tx_hash_list"]))
    rpc(D, "generateblocks", {"amount_of_blocks": 2, "wallet_address": addr_a})
    rpc(B, "refresh")
    assert rpc(B, "get_balance")["balance"] == 0, "sweep_all left a balance"
    info = rpc(D, "get_info")
    print("height", info["height"], "tx_count", info["tx_count"], "pool", info["tx_pool_size"])
    print("SMOKE OK")


try:
    main()
finally:
    for port in (A, B, P):
        try:
            rpc(port, "stop_wallet", timeout=10)
        except Exception:
            pass
    try:
        rpc(D, "stop_daemon", path="/stop_daemon", timeout=10)
    except Exception:
        pass
    for p in procs:
        try:
            p.wait(60)
        except subprocess.TimeoutExpired:
            p.kill()
    if os.environ.get("MYT_KEEP_TEST_DIR"):
        print("test directory:", WORK)
    else:
        shutil.rmtree(WORK, ignore_errors=True)
