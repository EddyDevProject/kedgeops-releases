# KedgeOps

Deterministic, no-AI security for Linux servers: configuration drift detection, egress control with
automatic braking, asset inventory with SBOM export, and a central console. This repository only publishes the signed binaries;
KedgeOps is proprietary software (see [LICENSE](LICENSE)).

Supported: Linux x86_64 (Ubuntu 22.04+, Debian 12+) with systemd. Egress control works on
virtual machines, physical servers and unprivileged LXC containers.

## Install

On Debian and Ubuntu, use the signed apt repository described in the [user guide](GUIDE.md) (or download the
`.deb` files from the [latest release](../../releases/latest) and run `sudo apt install ./<file>.deb`).
On other systemd systems, use the script:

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

## Quick start (Debian and Ubuntu)

Add the repository on every machine, once. The fingerprint shown by `gpg` must be
`DCB3 ECC5 0668 AE44 9F7F 6D25 8C88 D38D 4D0B F6C9`:

    sudo curl -fsSL https://raw.githubusercontent.com/EddyDevProject/kedgeops-releases/gh-pages/kedgeops.gpg -o /usr/share/keyrings/kedgeops.gpg
    gpg --show-keys /usr/share/keyrings/kedgeops.gpg
    printf 'Types: deb\nURIs: https://raw.githubusercontent.com/EddyDevProject/kedgeops-releases/gh-pages\nSuites: stable\nComponents: main\nSigned-By: /usr/share/keyrings/kedgeops.gpg\n' | sudo tee /etc/apt/sources.list.d/kedgeops.sources
    sudo apt update

On the server, as root (choose your own secrets, 12 characters or more, and the name or IP that agents will use):

    apt install kedgeops-server
    export PASSPHRASE='choose-a-long-passphrase' ADMIN_PASSWORD='choose-the-console-password'
    printf '%s' "$PASSPHRASE" > /etc/kedgeops-server/passphrase && chmod 600 /etc/kedgeops-server/passphrase
    runuser -u kedgeops-server -- env KEDGEOPS_KEY_PASSPHRASE="$PASSPHRASE" KEDGEOPS_ADMIN_PASSWORD="$ADMIN_PASSWORD" \
        kedgeops-server init -data /var/lib/kedgeops-server -names kedgeops.example.org
    systemctl enable --now kedgeops-server
    runuser -u kedgeops-server -- kedgeops-server token -data /var/lib/kedgeops-server    # prints the enrolment token

On each machine to protect, as root (use the token printed above):

    apt install kedgeops-agent
    sed -i 's#^  url: .*#  url: https://kedgeops.example.org:8443#' /etc/kedgeops/kedgeops.yaml
    systemctl enable kedgeops-agent
    KEDGEOPS_TOKEN='<token>' kedgeops-agent init
    systemctl start kedgeops-agent

Open `https://kedgeops.example.org:8443` and sign in with the console password. The host appears in the
console within a minute, in LEARNING mode. For the details, the console and maintenance, read the [user guide](GUIDE.md).

## Notes

- The software sends no data to its author; it talks only to your own server and the notification
  channels you configure.
- `egress.bpf.c` is the eBPF program loaded into the kernel. It is GPL-2.0-only because the kernel
  requires it ([GPL-2.0.txt](GPL-2.0.txt)); the rest of KedgeOps is proprietary.
- Third-party licenses are in `THIRD_PARTY_NOTICES.txt` inside every archive.
