# MYT

MYT is a Monero-based Proof-of-Work privacy chain with a fixed supply of
21,000,000 MYT. Mainnet has been live since 2026-03-08 (fair launch, no
premine, no ICO, no team allocation).

[Website](https://myt-coin.com) · [Explorer](https://explorer.myt-coin.com) ·
[MYT Machine](https://github.com/MYT-Core/MYT-Machine) ·
[BitcoinTalk](https://bitcointalk.org/index.php?topic=5577468.0) ·
[Discord](https://discord.gg/nuWjx7kvqp)

## Current release

[`v1.1.3-mainnet`](https://github.com/MYT-Core/MYT/releases/tag/v1.1.3-mainnet) is a
security update without consensus changes. It builds on `v1.1.2-mainnet` (strict
RPC request framing, refusal of browser requests to the RPC, the genesis check
at start, the wallet start-height repair) and adds:

- the RPC login (`--rpc-login`, on by default for `myt-wallet-rpc`) is tied to the
  requested URL, and requests that are refused (no or wrong login, or from a
  web page) are answered without storing their body, so they can no longer
  fill the memory of a node or wallet
- with your own CA (`--daemon-ssl-ca-certificates` plus
  `--daemon-ssl-allow-chained`) the certificate must also match the host name
  or IP address you connect to
- `MYTLauncher.exe` protects the local mining node with a random RPC login,
  so other programs and users on the PC can no longer stop it or redirect its
  mining
- on Windows, a node in a console window that is stopped with `stop_daemon`
  now exits instead of waiting for a key press
- the fixes of upstream Monero v0.18.5.5, among them a limit for pingback
  connections per subnet, a data race when sending over TLS, strict handling of
  truncated integers and the same timestamp check for alternative chains as for
  the main chain
- Unbound 1.26.3 in the Windows build

If you use your own CA and connect by IP address while the certificate only
names the host (or the other way round), the wallet now refuses the node: use
the matching address, add it to the certificate, or pin the certificate
fingerprint instead.

To update a node, stop `mytd`, replace the binaries and start it again. No resync
is needed. Nodes and miners still on `v1.0.3-mainnet`, `v1.1.0-mainnet`,
`v1.1.1-mainnet` or `v1.1.2-mainnet` keep working: all these versions accept each
other's blocks and transactions.

## Network

| Parameter | Value |
|---|---|
| Proof of work | RandomX (rx/0), active since HF12 at height 28,895 |
| Block target | 60 seconds |
| Block reward | 5 MYT + fees until the first halving |
| Halving | every 2,102,400 blocks |
| Maximum supply | 21,000,000 MYT, consensus-enforced since HF17 at height 162,084 |
| Tail emission | none |
| Ring size | 16 |
| Mainnet ports | 39080 P2P · 39081 RPC · 39082 ZMQ |
| Testnet ports | 38080 P2P · 38081 RPC · 38082 ZMQ |

## Binaries

- `mytd` – node and solo miner
- `myt-wallet-cli` – command-line wallet
- `myt-wallet-rpc` – wallet RPC server
- `MYTLauncher.exe` – Windows launcher (mining mode with a local node, or an
  online wallet that requires the SHA-256 TLS fingerprint of the remote node)

## Verify releases

Releases from `v1.0.3-mainnet` on include:

- `myt-<version>-win64.zip`
- `myt-<version>-linux-x86_64.tar.gz`
- `SHA256SUMS.txt`
- `SHA256SUMS.txt.asc` – detached signature over `SHA256SUMS.txt`
- `MYT_RELEASE_PUBKEY.asc` – MYT release public key

```text
MYT release key fingerprint
23A9 FA9F A90F 2901 6A3C  9A40 E3DD A543 E9DE 9A03
```

The fingerprint is also published on [myt-coin.com](https://myt-coin.com), in
the [MYT Machine README](https://github.com/MYT-Core/MYT-Machine#verifying-releases)
and in the first post of the BitcoinTalk ANN thread. Compare it in at least two
of these places before trusting the key.

```bash
gpg --import MYT_RELEASE_PUBKEY.asc
gpg --fingerprint 23A9FA9FA90F29016A3C9A40E3DDA543E9DE9A03
gpg --verify SHA256SUMS.txt.asc SHA256SUMS.txt
sha256sum -c SHA256SUMS.txt
```

Only run a binary if `gpg --verify` reports a good signature from the
fingerprint above and its checksum reports `OK`. Releases before
`v1.0.3-mainnet` publish SHA-256 checksums only.

## Tests

`tests/myt/` holds the MYT-specific tests: a regtest smoke test, a mixed-version
network test that runs a previous release and a new build side by side, and the
unit test runner used by CI. See [tests/myt/README.md](tests/myt/README.md).

## Solo mining

```bash
./mytd --start-mining <YOUR_MYT_ADDRESS> --mining-threads <PHYSICAL_CORES>
```

Or start `mytd` and enter `start_mining <YOUR_MYT_ADDRESS> <THREADS>` in the
daemon console. On Windows, use the launcher's Mining Mode.

## Attribution and License

MYT is a fork based on Monero code.

- Original upstream: Monero
- License: BSD-3-Clause (see `LICENSE`)
- MYT-specific modifications are included in this repository

## Repository Notes

This repository contains the protocol and node software. The explorer
([myt-explorer](https://github.com/MYT-Core/myt-explorer)), the website and
public infrastructure are maintained separately.
