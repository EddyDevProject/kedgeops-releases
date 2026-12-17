# KedgeOps

Deterministic, no-AI security for Linux servers: configuration drift detection, egress control with
automatic braking, and a central console. This repository only publishes the signed binaries;
KedgeOps is proprietary software (see [LICENSE](LICENSE)).

Supported: Linux x86_64 (Ubuntu 22.04+, Debian 12+) with systemd. Egress control needs eBPF with BTF.

## Install

On Debian and Ubuntu, download `kedgeops-agent_<version>_amd64.deb` (every machine) and
`kedgeops-server_<version>_amd64.deb` (the server) from the [latest release](../../releases/latest) and run
`sudo apt install ./<file>.deb`. On other systemd systems, use the script:

    curl -fsSL https://github.com/EddyDevProject/kedgeops-releases/releases/latest/download/install.sh | sudo sh

A specific version: `... | sudo sh -s -- v0.1.0`. The script downloads the release, verifies the
signature of `SHA256SUMS` against the key below and the checksum of the archive, and only then
installs `/usr/local/bin/kedgeops-{agent,server}`, `kedgeops` and the systemd units. It does not
enable or start anything. If you prefer, download the files from the
[releases](../../releases) page and verify them by hand:

    echo "kedgeops-release $(cat release-key.pub)" > signers
    ssh-keygen -Y verify -f signers -I kedgeops-release -n kedgeops-release -s SHA256SUMS.sig < SHA256SUMS
    sha256sum -c --ignore-missing SHA256SUMS

Release signing key (Ed25519, also in `release-key.pub`):

    ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIHDp5Xpa7baQ7vjK1wOJ7LeQAUYNyaBeaeTV3cLlffsT

**Next:** read the [user guide](GUIDE.md) to set up the server, enrol the agents and use the console.

## Notes

- The software sends no data to its author; it talks only to your own server and the notification
  channels you configure.
- `egress.bpf.c` is the eBPF program loaded into the kernel. It is GPL-2.0-only because the kernel
  requires it ([GPL-2.0.txt](GPL-2.0.txt)); the rest of KedgeOps is proprietary.
- Third-party licenses are in `THIRD_PARTY_NOTICES.txt` inside every archive.
