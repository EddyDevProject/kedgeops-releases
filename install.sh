#!/bin/sh
# KedgeOps installer. Downloads a release, checks its signature and checksum,
# and installs the files. It does not enable or start anything.
#   curl -fsSL https://github.com/EddyDevProject/kedgeops-releases/releases/latest/download/install.sh | sudo sh
#   ... | sudo sh -s -- v0.1.0        (a specific version)
set -eu
repo=EddyDevProject/kedgeops-releases
pubkey='ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIHDp5Xpa7baQ7vjK1wOJ7LeQAUYNyaBeaeTV3cLlffsT'
[ "$(id -u)" = 0 ] || { echo "run as root"; exit 1; }
[ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ] || { echo "only Linux x86_64 is supported"; exit 1; }
for c in curl tar sha256sum ssh-keygen; do command -v $c >/dev/null || { echo "missing: $c"; exit 1; }; done
ver=${1:-}
if [ -n "$ver" ]; then base=https://github.com/$repo/releases/download/$ver
else base=https://github.com/$repo/releases/latest/download
	ver=$(curl -fsSLI -o /dev/null -w '%{url_effective}' https://github.com/$repo/releases/latest | sed 's#.*/##')
fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
name=kedgeops-$ver-linux-amd64
echo "downloading KedgeOps $ver"
for f in SHA256SUMS SHA256SUMS.sig $name.tar.gz; do curl -fsSL -o "$tmp/$f" "$base/$f"; done
echo "kedgeops-release $pubkey" > "$tmp/signers"
ssh-keygen -Y verify -f "$tmp/signers" -I kedgeops-release -n kedgeops-release -s "$tmp/SHA256SUMS.sig" < "$tmp/SHA256SUMS" >/dev/null \
	|| { echo "signature check FAILED: nothing installed"; exit 1; }
( cd "$tmp" && grep " $name.tar.gz\$" SHA256SUMS | sha256sum -c - >/dev/null ) || { echo "checksum FAILED: nothing installed"; exit 1; }
tar -C "$tmp" -xzf "$tmp/$name.tar.gz"
d=$tmp/$name
install -m 755 $d/kedgeops-agent $d/kedgeops-server $d/kedgeops /usr/local/bin/
install -D -m 644 $d/kedgeops-server.sysusers /etc/sysusers.d/kedgeops-server.conf
install -m 644 $d/kedgeops-server.service $d/kedgeops-agent.service /etc/systemd/system/
[ -e /etc/kedgeops/kedgeops.yaml ] || install -D -m 644 $d/kedgeops.yaml /etc/kedgeops/kedgeops.yaml
install -d -m 755 /usr/local/share/doc/kedgeops
install -m 644 $d/LICENSE $d/THIRD_PARTY_NOTICES.txt /usr/local/share/doc/kedgeops/
systemd-sysusers /etc/sysusers.d/kedgeops-server.conf 2>/dev/null || true
systemctl daemon-reload 2>/dev/null || true
echo "installed KedgeOps $ver in /usr/local/bin. Next: see the README, 'Server' and 'Agent'."
