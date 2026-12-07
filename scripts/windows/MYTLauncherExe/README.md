# MYTLauncher.exe (Simple Win GUI)

Classic, simple Windows Forms launcher for MYT binaries:

- `mytd.exe`
- `myt-wallet-cli.exe`
- `myt-wallet-rpc.exe`

## Build on Windows

1. Install the .NET 10 SDK (LTS). The launcher is published self-contained, so
   users do not need .NET installed.
2. Run:

```bat
build_launcher.bat
```

Output:

- `publish\MYTLauncher.exe`

## Use

Put `MYTLauncher.exe` in the same folder as:

- `mytd.exe`
- `myt-wallet-cli.exe`
- `myt-wallet-rpc.exe`

Then start `MYTLauncher.exe`.

## Note

`start_mining` against a remote restricted public node is blocked by design.
Mining should be done against a local node.

## Local node login

The local node (Mining Mode) only accepts RPC requests with a login, so other
programs and other users on the PC cannot stop mining or mine to another
address. The launcher creates a random login once and keeps it in
`%LOCALAPPDATA%\myt\local-rpc-login` (in your own user profile, which other
standard users cannot read). It
passes it to `mytd.exe` (`--rpc-login`) and to the wallet it opens
(`--daemon-login`). To use the local node from another tool, give that tool the
same login, e.g. `myt-wallet-cli.exe --daemon-login <content of the file>`.
A node that was started by an older launcher keeps running without a login
until it is restarted.


## Online wallet TLS

Enter the node hostname, RPC port and SHA-256 TLS certificate fingerprint.
Obtain the fingerprint from your node operator over an authenticated channel.
On the node, read it directly from the configured certificate with
`openssl x509 -in daemon-cert.pem -noout -fingerprint -sha256`. The launcher
requires TLS and opens the remote daemon in untrusted mode. Use the local
wallet and node mode when you do not have a verified remote fingerprint.
