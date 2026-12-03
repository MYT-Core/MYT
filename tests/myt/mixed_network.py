"""Mixed-version network test: an earlier MYT Core release (old) and this build (new) on one
regtest network. Use it before every release to show that nodes and miners that do not update
keep working with the new version.

Usage:  python3 mixed_network.py <old-bin-dir> <new-bin-dir>
Each bin dir must contain mytd and myt-wallet-rpc. Ports 48080-48083 and 58080-58083 must be free.

The two nodes are connected only to each other (--add-exclusive-node). Checks, in both
directions: blocks mined by one version are accepted by the other, transactions created by
one version are relayed to and mined by the other, the built-in RandomX miner works on both,
a fork between the versions is resolved identically, and honest reserve proofs verify across
versions.
"""
import json, os, subprocess, sys, tempfile, time, urllib.request

OLD_BIN, NEW_BIN = sys.argv[1], sys.argv[2]
WORK = tempfile.mkdtemp(prefix="myt-mixed-")
NODES = {
    "old": {"bin": OLD_BIN, "p2p": 58080, "rpc": 58081, "zmq": 58082, "wallet": 58083, "peer": 48080},
    "new": {"bin": NEW_BIN, "p2p": 48080, "rpc": 48081, "zmq": 48082, "wallet": 48083, "peer": 58080},
}
procs = {}


def call(port, method, params=None, path="/json_rpc", timeout=600):
    body = {"jsonrpc": "2.0", "id": "0", "method": method, "params": params or {}} if path == "/json_rpc" else (params or {})
    req = urllib.request.Request(f"http://127.0.0.1:{port}{path}", json.dumps(body).encode(),
                                 {"Content-Type": "application/json"})
    r = json.load(urllib.request.urlopen(req, timeout=timeout))
    if path == "/json_rpc":
        if "error" in r:
            raise RuntimeError(f"{port} {method}: {r['error']}")
        return r["result"]
    return r


def start_node(name, connected=True):
    n = NODES[name]
    args = [os.path.join(n["bin"], "mytd"), "--regtest", "--fixed-difficulty", "1",
            "--data-dir", os.path.join(WORK, name), "--p2p-bind-ip", "127.0.0.1",
            "--p2p-bind-port", str(n["p2p"]), "--rpc-bind-port", str(n["rpc"]),
            "--zmq-rpc-bind-port", str(n["zmq"]), "--allow-local-ip", "--no-igd",
            "--disable-dns-checkpoints", "--keep-fakechain", "--non-interactive", "--log-level", "1",
            "--log-file", os.path.join(WORK, name + ".log")]
    args += ["--add-exclusive-node", f"127.0.0.1:{n['peer']}"] if connected else ["--offline"]
    procs[name] = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(120):
        try:
            call(n["rpc"], "get_info", timeout=5)
            return
        except Exception:
            time.sleep(0.5)
    raise RuntimeError(f"{name} node did not start")


def stop_node(name):
    try:
        call(NODES[name]["rpc"], "stop_daemon", path="/stop_daemon", timeout=10)
    except Exception:
        pass
    try:
        procs[name].wait(60)
    except subprocess.TimeoutExpired:
        procs[name].kill()
        procs[name].wait()


def start_wallet(name):
    n = NODES[name]
    os.makedirs(os.path.join(WORK, "w_" + name), exist_ok=True)
    procs["w_" + name] = subprocess.Popen(
        [os.path.join(n["bin"], "myt-wallet-rpc"), "--daemon-address", f"127.0.0.1:{n['rpc']}",
         "--rpc-bind-port", str(n["wallet"]), "--wallet-dir", os.path.join(WORK, "w_" + name),
         "--disable-rpc-login", "--trusted-daemon", "--allow-mismatched-daemon-version",
         "--non-interactive", "--log-file", os.path.join(WORK, f"w_{name}.log")],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(120):
        try:
            call(n["wallet"], "get_version", timeout=5)
            return
        except Exception:
            time.sleep(0.5)
    raise RuntimeError(f"{name} wallet did not start")


def top(name):
    for _ in range(600):
        r = call(NODES[name]["rpc"], "get_last_block_header")
        h = r.get("block_header") or {}
        if r.get("status") == "OK" and h.get("hash"):
            return h["height"], h["hash"]
        time.sleep(0.5)  # node still starting or busy
    raise RuntimeError(f"{name} node did not report its top block")


def wait_same_tip(timeout=300):
    t0 = time.time()
    while time.time() - t0 < timeout:
        a, b = top("old"), top("new")
        if a == b:
            return a
        time.sleep(1)
    raise AssertionError(f"tips differ after {timeout}s: old {top('old')} new {top('new')}")


def pool(name):
    return call(NODES[name]["rpc"], "", path="/get_transaction_pool_hashes").get("tx_hashes", []) or []


def wait_in_pool(name, txid, timeout=120):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if txid in pool(name):
            return
        time.sleep(1)
    raise AssertionError(f"tx {txid[:12]} not relayed to {name} node")


def mine(name, count, addr):
    call(NODES[name]["rpc"], "generateblocks", {"amount_of_blocks": count, "wallet_address": addr})


def ok(step):
    print(f"PASS  {step}", flush=True)


try:
    for name in ("old", "new"):
        start_node(name)
        start_wallet(name)
    W_OLD, W_NEW = NODES["old"]["wallet"], NODES["new"]["wallet"]
    for port, name in ((W_OLD, "old"), (W_NEW, "new")):
        call(port, "create_wallet", {"filename": name, "language": "English"})
    a_old = call(W_OLD, "get_address")["address"]
    a_new = call(W_NEW, "get_address")["address"]
    print("versions:", call(NODES["old"]["rpc"], "get_info")["version"], "/",
          call(NODES["new"]["rpc"], "get_info")["version"], "| work dir", WORK, flush=True)

    # 1 + 2: blocks mined by one version are accepted by the other
    mine("old", 70, a_old)
    ok(f"old mines 70 blocks, new accepts them (height {wait_same_tip()[0]})")
    mine("new", 70, a_new)
    ok(f"new mines 70 blocks, old accepts them (height {wait_same_tip()[0]})")

    # 3: new wallet -> new node -> relayed to old node -> mined by old node
    call(W_NEW, "refresh")
    tx1 = call(W_NEW, "transfer", {"destinations": [{"amount": 7_000_000_000, "address": a_old}]})["tx_hash"]
    wait_in_pool("old", tx1)
    mine("old", 1, a_old)
    wait_same_tip()
    assert tx1 not in pool("new") and tx1 not in pool("old")
    ok(f"tx from new wallet relayed to old and mined by old ({tx1[:12]})")

    # 4: old wallet -> old node -> relayed to new node -> mined by new node
    call(W_OLD, "refresh")
    tx2 = call(W_OLD, "transfer", {"destinations": [{"amount": 3_000_000_000, "address": a_new}]})["tx_hash"]
    wait_in_pool("new", tx2)
    mine("new", 1, a_new)
    wait_same_tip()
    assert tx2 not in pool("new") and tx2 not in pool("old")
    ok(f"tx from old wallet relayed to new and mined by new ({tx2[:12]})")

    # 5: built-in RandomX miner on each node, the other version follows
    for name, addr, label in (("new", a_new, "new"), ("old", a_old, "old")):
        h0 = top(name)[0]
        call(NODES[name]["rpc"], "", {"miner_address": addr, "threads_count": 1,
                                      "do_background_mining": False, "ignore_battery": True}, path="/start_mining")
        t0 = time.time()
        while top(name)[0] < h0 + 3 and time.time() - t0 < 300:
            time.sleep(2)
        call(NODES[name]["rpc"], "", path="/stop_mining")
        time.sleep(3)
        h = wait_same_tip()[0]
        assert h >= h0 + 3, f"{label} built-in miner found no blocks"
        ok(f"{label} built-in miner found {h - h0} blocks, the other version accepts them (height {h})")

    # 6: confirmations and balances on both sides
    mine("old", 6, a_old)
    mine("new", 6, a_new)
    wait_same_tip()
    call(W_OLD, "refresh"); call(W_NEW, "refresh")
    got_old = [t for t in call(W_OLD, "get_transfers", {"in": True})["in"] if t["txid"] == tx1]
    got_new = [t for t in call(W_NEW, "get_transfers", {"in": True})["in"] if t["txid"] == tx2]
    assert got_old and got_old[0]["amount"] == 7_000_000_000 and got_old[0]["confirmations"] >= 10
    assert got_new and got_new[0]["amount"] == 3_000_000_000 and got_new[0]["confirmations"] >= 10
    ok("old wallet received 7 MYT, new wallet received 3 MYT, both with 10+ confirmations")

    # 7: forks between the versions resolve the same way on both nodes
    def fork(old_blocks, new_blocks):
        for name in ("old", "new"):
            stop_node(name)
        for name in ("old", "new"):
            start_node(name, connected=False)
        mine("old", old_blocks, a_old)
        mine("new", new_blocks, a_new)
        sides = {"old": top("old"), "new": top("new")}
        assert sides["old"] != sides["new"]
        for name in ("old", "new"):
            stop_node(name)
        for name in ("old", "new"):
            start_node(name)
        return sides, wait_same_tip()

    sides, final = fork(3, 5)
    assert final == sides["new"], f"did not converge on the heavier new branch: {final} vs {sides}"
    ok(f"fork 3 (old) vs 5 (new) blocks: old reorganized onto the new branch (height {final[0]})")
    sides, final = fork(4, 2)
    assert final == sides["old"], f"did not converge on the heavier old branch: {final} vs {sides}"
    ok(f"fork 4 (old) vs 2 (new) blocks: new reorganized onto the old branch (height {final[0]})")

    # 8: honest reserve proofs verify across versions; balances survived the reorgs
    call(W_OLD, "refresh"); call(W_NEW, "refresh")
    p_old = call(W_OLD, "get_reserve_proof", {"all": True, "message": "x"})["signature"]
    r1 = call(W_NEW, "check_reserve_proof", {"address": a_old, "message": "x", "signature": p_old})
    p_new = call(W_NEW, "get_reserve_proof", {"all": True, "message": "x"})["signature"]
    r2 = call(W_OLD, "check_reserve_proof", {"address": a_new, "message": "x", "signature": p_new})
    assert r1["good"] and r2["good"], (r1, r2)
    ok(f"reserve proofs: old proof verified by new ({r1['total'] / 1e9:.1f} MYT), "
       f"new proof verified by old ({r2['total'] / 1e9:.1f} MYT)")

    o = call(NODES["old"]["rpc"], "get_info"); n = call(NODES["new"]["rpc"], "get_info")
    print(f"final: height {o['height']}/{n['height']}, top {top('old')[1][:16]} / {top('new')[1][:16]}, "
          f"txs {o['tx_count']}/{n['tx_count']}")
    print("MIXED NETWORK OK")
finally:
    for name in ("w_old", "w_new"):
        if name in procs:
            procs[name].terminate()
    for name in ("old", "new"):
        if name in procs and procs[name].poll() is None:
            stop_node(name)
