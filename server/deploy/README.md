# Deploying the online server on Oracle Cloud (Always Free)

Scripts for the online server's VM. Nothing about the account is in the
repo: the scripts read the local OCI config (`~/.oci/config`), and the
VM's address goes to a local file (`~/.oci/gdl-online.env`) that is never
committed. Don't paste the address, OCIDs or keys into issues, PRs or
docs; call it "the Oracle VM".

| File | What |
| --- | --- |
| `create_vm.py` | Makes (or finds) the network and the VM, Always Free only |
| `udp_echo.py`, `gdl-online-echo.service` | The placeholder: a UDP echo on 47475, until the relay (`server/`, docs/online.md) replaces it |
| `echo_test.py` | Sends a few datagrams to the VM's 47475 and counts the echoes |
| `deploy_relay.py`, `gdl-relay.service` | Puts the relay on the VM in the echo's place and asks it for its counts |

## Once

1. The OCI CLI, in a venv in the user folder (it brings the `oci` Python
   package the scripts use):

   ```powershell
   python -m venv $env:USERPROFILE\.oci-cli
   & $env:USERPROFILE\.oci-cli\Scripts\python.exe -m pip install oci-cli
   & $env:USERPROFILE\.oci-cli\Scripts\oci.exe os ns get   # the config works
   ```

2. A key pair for the VM, outside the repo:

   ```powershell
   ssh-keygen -t ed25519 -C gdl-online -f $env:USERPROFILE\.ssh\gdl-online
   ```

## Making the VM

```powershell
& $env:USERPROFILE\.oci-cli\Scripts\python.exe server\deploy\create_vm.py --ssh-key $env:USERPROFILE\.ssh\gdl-online.pub --retry-for 480
```

- **Network**: a VCN with one public subnet, an internet gateway and a
  default route, and a security list with TCP 22 and UDP 47475 in from
  anywhere (and ICMP "fragmentation needed"), everything out. Made once,
  found by name after.
- **VM**: `VM.Standard.A1.Flex` with 1 OCPU and 6 GB, else
  `VM.Standard.E2.1.Micro` where the region offers it, on Canonical Ubuntu
  24.04 (22.04 if 24.04 isn't there for the shape), the default 50 GB boot
  volume and the free ephemeral public address. No reserved address, block
  volume or load balancer.
- **Always Free only**: before launching it counts the account's A1 OCPUs
  and memory, E2.1.Micro VMs and volume space, and stops if the VM would go
  past the allowance (4 A1 OCPUs and 24 GB, 2 E2.1.Micro, 200 GB).
- **Capacity**: A1 is often full. `--retry-for MINUTES` keeps trying
  every `--retry-every` minutes (5 by default) across the region's
  availability domains. E2.1.Micro isn't offered in every region (not in
  us-chicago-1, for one).
- **cloud-init**: no password logins (and no root login) over SSH,
  unattended upgrades on, UDP 47475 opened in the image's own iptables
  (saved with netfilter-persistent), and the echo service started.
- Settings: `OCI_CONFIG_FILE`, `OCI_CONFIG_PROFILE`, `OCI_REGION`,
  `OCI_COMPARTMENT` (default: the tenancy's root compartment), `--name`
  (default `gdl-online`), `--env-file`.

Then, from any network:

```powershell
python server\deploy\echo_test.py
```

`echo_test: 5 of 5 echoed, round trip ...` means the VM is reachable on
UDP 47475. Log in with `ssh -i ~/.ssh/gdl-online ubuntu@<the address in
the env file>`.

## The relay

Once the echo answers, replace it with the server:

```powershell
python server\deploy\deploy_relay.py
```

It builds `server/` for linux/arm64 (`--arch amd64` for an E2.1.Micro),
copies the binary and `gdl-relay.service` over SSH (the key from `--key`,
`~/.ssh/gdl-online` by default), installs them under `/opt/gdl-online`,
stops and disables `gdl-online-echo`, starts `gdl-relay` (a systemd
service with a dynamic user, no write access anywhere, 256 MB at most),
and then asks it `-status` from this machine. Run it again to update the
server; rooms in memory are lost on the restart. On the VM,
`journalctl -u gdl-relay` has its counts every 10 minutes.

To play through it, set `[net] server` in the players' own gdl.ini (or
`GDL_NET_SERVER`) to the VM's address; it stays empty in the repo.

| Date | Run | Result |
| --- | --- | --- |
| 2026-11-26 | create_vm.py retry until A1 capacity came (after the account moved to Pay As You Go) | VM.Standard.A1.Flex, 1 OCPU, 6 GB, 50 GB boot: the account's whole use, inside Always Free (4 OCPUs, 24 GB, 200 GB). echo_test 5 of 5, 15-31 ms from the PC. |
| 2026-11-26 | deploy_relay.py | Service active; `-status` from the PC: up 3 s, 0 rooms, answered in 30 ms. |
