# MYT

MYT is a Monero-based Proof-of-Work privacy chain with a fixed supply of
21,000,000 MYT. Mainnet has been live since 2026-03-08 (fair launch, no
premine, no ICO, no team allocation).

[Website](https://myt-coin.com) · [Explorer](https://explorer.myt-coin.com) ·
[MYT Machine](https://github.com/MYT-Core/MYT-Machine) ·
[BitcoinTalk](https://bitcointalk.org/index.php?topic=5577468.0) ·
[Discord](https://discord.gg/nuWjx7kvqp)

## Current release

[`v1.1.2-mainnet`](https://github.com/MYT-Core/MYT/releases/tag/v1.1.2-mainnet) is a
security update without consensus changes. It builds on `v1.1.1-mainnet` (the
security fixes of upstream Monero up to v0.18.5.4, RandomX v1.2.3, mainnet
checkpoints every 10,000 blocks checked at every start) and adds:

- `myt-wallet-rpc` limits the size of a request while reading it (new option
  `--rpc-max-request-size`, default 32 MiB); node and wallet RPC refuse
  requests with an ambiguous length (repeated or malformed `Content-Length`,
  any `Transfer-Encoding`)
- node and wallet RPC refuse requests from web pages (browser `Origin` /
  `Sec-Fetch-*` headers) unless the origin is allowed with
  `--rpc-access-control-origins`, so a website can no longer stop a local
  node, redirect its mining or use an unprotected wallet RPC
- a node whose database does not match the genesis checkpoint stops at start
  instead of running on a foreign chain
- the repaired start height of old offline-created wallets is saved, so they
  are no longer rescanned from block 0 every time they are opened
- OpenSSL 3.5.10 and Unbound 1.26.2 in the Windows build

To update a node, stop `mytd`, replace the binaries and start it again. No resync
is needed. Nodes and miners still on `v1.0.3-mainnet`, `v1.1.0-mainnet` or
`v1.1.1-mainnet` keep working: all these versions accept each other's blocks and
transactions.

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
