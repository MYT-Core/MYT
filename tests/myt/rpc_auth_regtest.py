"""RPC login and TLS checks of MYT Core against real binaries (regtest, local only).

Usage:  python3 rpc_auth_regtest.py <bin-dir> [<previous-release-bin-dir> ...]

<bin-dir> must contain mytd and myt-wallet-rpc. Everything runs offline on 127.0.0.1 (ports 48180-48199)
in a temporary directory. Checks:

1 Digest login of mytd (--rpc-login): no or wrong credentials are refused; a digest is valid only for
  the request URI it was made for and only with an exact algorithm name; a refused request with a body
  leaves the keep-alive connection usable.
2 Unauthenticated bodies: myt-wallet-rpc (32 MB request limit) gets three unauthenticated 30 MB bodies
  at once; the peak memory growth is reported for this build and every previous release given.
3 Login compatibility: every myt-wallet-rpc (this build and the previous releases) logs in to this mytd
  with --daemon-login, and this myt-wallet-rpc logs in to every previous mytd.
4 TLS with a user CA (--daemon-ssl-ca-certificates + --daemon-ssl-allow-chained): the wallet accepts the
  node's certificate only for the host name in it; a previous release is shown for comparison.

Requires curl and openssl. Prints "RPC AUTH OK" when every check of this build passed.
"""
import hashlib, http.client, json, os, re, shutil, socket, subprocess, sys, tempfile, time, urllib.request

BIN = sys.argv[1]
PREV = sys.argv[2:]
WORK = tempfile.mkdtemp(prefix="myt-rpcauth-")
USER, PASSWORD = "myt", "regtest-only-password"
procs = []
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def label(bin_dir):
    return "this build" if bin_dir == BIN else os.path.basename(os.path.dirname(os.path.dirname(bin_dir)))


def start(args, name):
    log = open(os.path.join(WORK, name + ".out"), "w")
    p = subprocess.Popen(args, stdout=log, stderr=subprocess.STDOUT)
    procs.append(p)
    return p


def stop(p):
    p.terminate()
    try:
        p.wait(30)
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait()


def wait_port(port, seconds=120):
    for _ in range(seconds * 2):
        try:
            socket.create_connection(("127.0.0.1", port), 1).close()
            return True
        except OSError:
            time.sleep(0.5)
    return False


def start_node(bin_dir, port, name, extra=()):
    p = start([os.path.join(bin_dir, "mytd"), "--regtest", "--offline", "--fixed-difficulty", "1",
               "--data-dir", os.path.join(WORK, name), "--p2p-bind-ip", "127.0.0.1", "--p2p-bind-port", str(port + 1),
               "--rpc-bind-port", str(port), "--zmq-rpc-bind-port", str(port + 2), "--no-igd", "--non-interactive",
               "--log-file", os.path.join(WORK, name + ".log"), *extra], name)
    if not wait_port(port):
        raise RuntimeError(f"{name} did not come up")
    return p


def start_wallet(bin_dir, port, name, daemon, extra=()):
    os.makedirs(os.path.join(WORK, name + "-wallets"), exist_ok=True)
    p = start([os.path.join(bin_dir, "myt-wallet-rpc"), "--daemon-address", daemon, "--rpc-bind-port", str(port),
               "--wallet-dir", os.path.join(WORK, name + "-wallets"), "--disable-rpc-login", "--trusted-daemon",
               "--allow-mismatched-daemon-version", "--non-interactive", "--log-level", "1",
               "--log-file", os.path.join(WORK, name + ".log"), *extra], name)
    if not wait_port(port):
        raise RuntimeError(f"{name} did not come up")
    return p


def wallet_rpc(port, method, params=None):
    req = urllib.request.Request(f"http://127.0.0.1:{port}/json_rpc",
                                 json.dumps({"jsonrpc": "2.0", "id": "0", "method": method, "params": params or {}}).encode(),
                                 {"Content-Type": "application/json"})
    return json.load(urllib.request.urlopen(req, timeout=120))


def wallet_reaches_daemon(port, name):
    """Creates a wallet and refreshes it; True if the wallet got blocks from its daemon."""
    wallet_rpc(port, "create_wallet", {"filename": name, "language": "English"})
    r = wallet_rpc(port, "refresh")
    if "error" in r:
        return False, r["error"].get("message", "")
    return True, ""


# ---------------------------------------------------------------- raw HTTP with digest

def request(port, method, path, headers=None, body=b"", conn=None):
    c = conn or http.client.HTTPConnection("127.0.0.1", port, timeout=60)
    c.request(method, path, body=body, headers=headers or {})
    r = c.getresponse()
    data = r.read()
    return r.status, dict((k.lower(), v) for k, v in r.getheaders()), data, c


def challenge(port, conn=None):
    status, headers, _, c = request(port, "GET", "/get_info", conn=conn)
    m = re.search(r'realm="([^"]*)".*?nonce="([^"]*)"', headers.get("www-authenticate", ""))
    return status, m.group(1), m.group(2), c


def md5(s):
    return hashlib.md5(s.encode()).hexdigest()


def digest(realm, nonce, method, uri, user=USER, password=PASSWORD, algorithm=None):
    ha1 = md5(f"{user}:{realm}:{password}")
    resp = md5(f"{ha1}:{nonce}:{md5(f'{method}:{uri}')}")
    alg = f", algorithm={algorithm}" if algorithm else ""
    return f'Digest username="{user}", realm="{realm}", nonce="{nonce}", uri="{uri}", response="{resp}"{alg}'


def curl_status(port, path, user, password):
    out = subprocess.run(["curl", "-s", "-o", "/dev/null", "-w", "%{http_code}", "--digest", "-u", f"{user}:{password}",
                          "-H", "Content-Type: application/json", f"http://127.0.0.1:{port}{path}"],
                         capture_output=True, text=True, timeout=60)
    return out.stdout.strip()


def test_node_login(port):
    print("== 1 digest login of mytd (this build)")
    p = start_node(BIN, port, "node-login", ["--rpc-login", f"{USER}:{PASSWORD}"])
    check(curl_status(port, "/get_info", USER, PASSWORD) == "200", "curl --digest with the right login: 200")
    check(curl_status(port, "/get_info", USER, "wrong") == "401", "curl --digest with a wrong password: 401")
    status, _, _, _ = request(port, "GET", "/get_info")
    check(status == 401, "no credentials: 401")

    _, realm, nonce, c = challenge(port)
    status, _, _, _ = request(port, "GET", "/get_height", {"Authorization": digest(realm, nonce, "GET", "/get_info")}, conn=c)
    check(status == 401, "digest made for /get_info, sent to /get_height: 401")

    _, realm, nonce, c = challenge(port)
    status, _, _, _ = request(port, "GET", "/get_info", {"Authorization": digest(realm, nonce, "GET", "/get_info", algorithm="MD5X")}, conn=c)
    check(status == 401, "algorithm=MD5X: 401")

    _, realm, nonce, c = challenge(port)
    auth = digest(realm, nonce, "GET", "/get_info")
    status, _, _, _ = request(port, "GET", "/get_info", {"Authorization": auth}, conn=c)
    check(status == 200, "right digest: 200")
    status, _, _, _ = request(port, "GET", "/get_info", {"Authorization": auth}, conn=c)
    check(status == 401, "same digest again (replay): 401")

    # refused request with a body, then a valid one on the same keep-alive connection
    _, realm, nonce, c = challenge(port)
    status, _, _, _ = request(port, "POST", "/json_rpc", {"Content-Type": "application/json"},
                              json.dumps({"jsonrpc": "2.0", "id": "0", "method": "get_info", "pad": "x" * 500000}).encode(), conn=c)
    check(status == 401, "unauthenticated 0.5 MB body: 401")
    _, headers, _, _ = request(port, "GET", "/get_info", conn=c)
    m = re.search(r'realm="([^"]*)".*?nonce="([^"]*)"', headers.get("www-authenticate", ""))
    body = json.dumps({"jsonrpc": "2.0", "id": "0", "method": "get_block_count"}).encode()
    status, _, data, _ = request(port, "POST", "/json_rpc", {"Authorization": digest(m.group(1), m.group(2), "POST", "/json_rpc"),
                                                            "Content-Type": "application/json"}, body, conn=c)
    check(status == 200 and b"count" in data, "same connection afterwards: authenticated json_rpc works")

    status, _, _, _ = request(port, "POST", "/json_rpc", {"Origin": "https://evil.example", "Content-Type": "text/plain"}, body)
    check(status == 403, "web page (foreign Origin) with a body: 403")
    stop(p)


# ---------------------------------------------------------------- memory of unauthenticated bodies

def peak_kb(pid):
    with open(f"/proc/{pid}/status") as f:
        return int(re.search(r"VmHWM:\s+(\d+)", f.read()).group(1))


def body_memory(bin_dir, port):
    os.makedirs(os.path.join(WORK, f"wallet-mem-{port}-wallets"), exist_ok=True)
    p = start([os.path.join(bin_dir, "myt-wallet-rpc"), "--daemon-address", "127.0.0.1:1", "--offline",
               "--rpc-bind-port", str(port), "--wallet-dir", os.path.join(WORK, f"wallet-mem-{port}-wallets"),
               "--rpc-login", f"{USER}:{PASSWORD}", "--non-interactive", "--log-file",
               os.path.join(WORK, f"wallet-mem-{port}.log")], f"wallet-mem-{port}")
    if not wait_port(port):
        raise RuntimeError("wallet-rpc did not come up")
    time.sleep(2)
    before = peak_kb(p.pid)
    size = 30 * 1024 * 1024
    socks = []
    for _ in range(3):
        s = socket.create_connection(("127.0.0.1", port), 30)
        s.sendall(f"POST /json_rpc HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: {size}\r\n\r\n".encode())
        socks.append(s)
    chunk = b"x" * (1024 * 1024)
    for _ in range(size // len(chunk) - 1):  # all but the last MB: the requests stay open
        for s in socks:
            s.sendall(chunk)
    time.sleep(2)
    during = peak_kb(p.pid)
    codes = []
    for s in socks:
        s.sendall(chunk)
        s.settimeout(60)
        codes.append(s.recv(64).split(b"\r\n", 1)[0].decode(errors="replace"))
        s.close()
    stop(p)
    return (during - before) // 1024, codes


def test_body_memory(port):
    print("== 2 three unauthenticated 30 MB bodies to myt-wallet-rpc (peak memory growth)")
    for i, b in enumerate([BIN] + PREV):
        grown, codes = body_memory(b, port + i)
        print(f"      {label(b)}: +{grown} MB, responses {codes}", flush=True)
        if b == BIN:
            check(all(c.startswith("HTTP/1.1 401") for c in codes), "this build answers 401 to each")
            check(grown < 40, f"this build does not hold the bodies in memory (+{grown} MB < 40 MB)")


# ---------------------------------------------------------------- login compatibility

def test_login_compat(port):
    print("== 3 --daemon-login between this build and previous releases")
    node = start_node(BIN, port, "node-compat", ["--rpc-login", f"{USER}:{PASSWORD}"])
    for i, b in enumerate([BIN] + PREV):
        w = start_wallet(b, port + 5 + i, f"wallet-compat-{i}", f"127.0.0.1:{port}", ["--daemon-login", f"{USER}:{PASSWORD}"])
        ok, msg = wallet_reaches_daemon(port + 5 + i, f"w{i}")
        check(ok, f"{label(b)} wallet -> this mytd with login {msg}")
        stop(w)
    stop(node)
    for i, b in enumerate(PREV):
        node = start_node(b, port, f"node-old-{i}", ["--rpc-login", f"{USER}:{PASSWORD}"])
        w = start_wallet(BIN, port + 5, f"wallet-old-{i}", f"127.0.0.1:{port}", ["--daemon-login", f"{USER}:{PASSWORD}"])
        ok, msg = wallet_reaches_daemon(port + 5, f"o{i}")
        check(ok, f"this wallet -> {label(b)} mytd with login {msg}")
        stop(w)
        stop(node)


# ---------------------------------------------------------------- TLS with a user CA

def openssl(*args):
    subprocess.run(["openssl", *args], check=True, capture_output=True, cwd=WORK)


def make_pki():
    openssl("req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256", "-nodes", "-days", "2",
            "-subj", "/CN=MYT regtest CA", "-keyout", "ca.key", "-out", "ca.pem",
            "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign,cRLSign")
    openssl("req", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256", "-nodes", "-subj", "/CN=localhost",
            "-keyout", "node.key", "-out", "node.csr")
    with open(os.path.join(WORK, "ext.cnf"), "w") as f:
        f.write("basicConstraints=critical,CA:FALSE\nsubjectAltName=DNS:localhost\n")
    openssl("x509", "-req", "-in", "node.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial", "-days", "2",
            "-extfile", "ext.cnf", "-out", "node.pem")


def tls_diagnostics():
    """Shown when a TLS check fails: certificate validity against the current clock (a stepping VM clock can
    make a certificate that is seconds old look 'not yet valid')."""
    for cert in ("ca.pem", "node.pem"):
        out = subprocess.run(["openssl", "x509", "-in", cert, "-noout", "-startdate"], capture_output=True, text=True, cwd=WORK)
        print(f"      {cert}: {out.stdout.strip()}, now {time.strftime('%Y-%m-%d %H:%M:%S', time.gmtime())} UTC", flush=True)


def test_tls_user_ca(port):
    print("== 4 TLS with a user CA (certificate names only 'localhost')")
    node = start_node(BIN, port, "node-tls", ["--rpc-ssl", "enabled", "--rpc-ssl-private-key", os.path.join(WORK, "node.key"),
                                              "--rpc-ssl-certificate", os.path.join(WORK, "node.pem")])
    tls = ["--daemon-ssl", "enabled", "--daemon-ssl-ca-certificates", os.path.join(WORK, "ca.pem"), "--daemon-ssl-allow-chained"]
    for i, b in enumerate([BIN] + PREV[-1:]):
        for host, expect in (("localhost", True), ("127.0.0.1", False)):
            w = start_wallet(b, port + 5, f"wallet-tls-{i}-{host}", f"{host}:{port}", tls)
            ok, msg = wallet_reaches_daemon(port + 5, f"t{i}{host.replace('.', '')}")
            stop(w)
            if b == BIN:
                check(ok == expect, f"this build, daemon address {host}: {'connects' if ok else 'refused'} (expected {'connects' if expect else 'refused'})")
                if ok != expect:
                    tls_diagnostics()
            else:
                print(f"      {label(b)}, daemon address {host}: {'connects' if ok else 'refused'} (previous behaviour)", flush=True)
    stop(node)


def main():
    # certificates first: by the TLS checks they are minutes old, so a VM clock that steps back
    # by some seconds cannot make them "not yet valid"
    make_pki()
    try:
        test_node_login(48180)
        test_body_memory(48183)
        test_login_compat(48190)
        test_tls_user_ca(48190)
    finally:
        for p in procs:
            if p.poll() is None:
                stop(p)
    if failures:
        print(f"RPC AUTH FAILED: {len(failures)} check(s); logs in {WORK}")
        sys.exit(1)
    shutil.rmtree(WORK, ignore_errors=True)
    print("RPC AUTH OK")


if __name__ == "__main__":
    main()
