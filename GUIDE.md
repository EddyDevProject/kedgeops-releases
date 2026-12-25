# KedgeOps user guide

KedgeOps has two parts:

- the **server** (control plane): one machine that keeps the history, serves the web console and sends
  notifications;
- the **agent**: runs on every Linux machine you want to protect and reports to the server.

The agent watches for configuration drift (listening ports, firewall rules, SSH keys, important files) and,
optionally, for data leaving the machine (egress). It never changes anything on its own except that, in
**PROTECT** mode, it slows down suspicious outbound traffic to 10 KB/s until you decide what to do.

KedgeOps does not use AI: every decision follows fixed rules. It sends nothing to its author.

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
console within a minute, in LEARNING mode. The details, and what to do with the console, are in the sections below.

## Requirements

- Linux x86_64 with systemd: Ubuntu 22.04+ or Debian 12+.
- Root access on every machine.
- Egress control uses eBPF where the kernel allows it. Elsewhere, as inside unprivileged LXC containers, the
  agent counts traffic with nftables on its own. There, a program that runs for less than a second may be shown
  as *unknown*, and on hosts with a kernel older than 6.11 a brake may apply to the destination for the whole
  container instead of a single service.
- The agents must reach the server on TCP port 8443.

## 1. Install the files

**Debian and Ubuntu, from the apt repository (recommended).** Add the repository once; after that `apt`
installs and updates KedgeOps like any other package.

    sudo curl -fsSL https://raw.githubusercontent.com/EddyDevProject/kedgeops-releases/gh-pages/kedgeops.gpg \
        -o /usr/share/keyrings/kedgeops.gpg
    gpg --show-keys /usr/share/keyrings/kedgeops.gpg      # must show the fingerprint below
    sudo tee /etc/apt/sources.list.d/kedgeops.sources <<'EOF'
    Types: deb
    URIs: https://raw.githubusercontent.com/EddyDevProject/kedgeops-releases/gh-pages
    Suites: stable
    Components: main
    Signed-By: /usr/share/keyrings/kedgeops.gpg
    EOF
    sudo apt update
    sudo apt install kedgeops-server      # on the server
    sudo apt install kedgeops-agent       # on every machine to protect

Signing key fingerprint: `DCB3 ECC5 0668 AE44 9F7F  6D25 8C88 D38D 4D0B F6C9`. Check it against this page
before you trust the repository. apt refuses any index or package that is not signed by this key.

**Debian and Ubuntu, from a downloaded file.** Download the `.deb` files from the
[latest release](https://github.com/EddyDevProject/kedgeops-releases/releases/latest) and run
`sudo apt install ./kedgeops-server_<version>_amd64.deb` (and the agent the same way). To check the download
first, also fetch `SHA256SUMS` and `SHA256SUMS.sig` and follow the verification steps in the
[README](README.md).

Either way the packages install the programs, the systemd services (disabled until you enable them), the
service user and, for the agent, the configuration file `/etc/kedgeops/kedgeops.yaml`. A package upgrade keeps
your changes to that file. Use `sudo apt remove` to remove the programs and keep data, and `sudo apt purge` to
remove everything (see *Uninstall*).

**Other Linux systems with systemd.** The installer script does the same without apt:

    curl -fsSL https://github.com/EddyDevProject/kedgeops-releases/releases/latest/download/install.sh | sudo sh

Neither method starts anything: the services are enabled in the steps below. If you used the packages, the
directories created in step 2 already exist, so those commands are harmless.

## 2. Set up the server

Pick the machine that will run the server. Choose two secrets of at least 12 characters:

- the **passphrase** protects the server keys. Keep it in your password manager: without it the server cannot
  start;
- the **operator password** is what you type to sign in to the console.

Run as root, replacing the names with the DNS name and/or IP address that agents and operators will use:

    export PASSPHRASE='choose-a-long-passphrase'
    export ADMIN_PASSWORD='choose-the-console-password'
    install -d -m 700 -o kedgeops-server -g kedgeops-server /var/lib/kedgeops-server
    install -d -m 700 /etc/kedgeops-server
    printf '%s' "$PASSPHRASE" > /etc/kedgeops-server/passphrase && chmod 600 /etc/kedgeops-server/passphrase
    runuser -u kedgeops-server -- env KEDGEOPS_KEY_PASSPHRASE="$PASSPHRASE" KEDGEOPS_ADMIN_PASSWORD="$ADMIN_PASSWORD" \
        kedgeops-server init -data /var/lib/kedgeops-server -names kedgeops.example.org,192.0.2.10
    systemctl enable --now kedgeops-server

Then clear the variables (`unset PASSPHRASE ADMIN_PASSWORD`) and open `https://<server>:8443` in a browser.
The server uses its own certificate authority, so the browser will warn about the certificate; the CA file is
`/var/lib/kedgeops-server/ca.pem` if you want to import it.

Always run `kedgeops-server` commands as the service user, as shown (`runuser -u kedgeops-server -- ...`).

Open TCP port 8443 to the agents and to the people who use the console, and to nobody else.

## 3. Enrol an agent

On the server, create a one-time enrolment token (valid for 24 hours):

    runuser -u kedgeops-server -- kedgeops-server token -data /var/lib/kedgeops-server

On the machine to protect, as root, set the server address in `/etc/kedgeops/kedgeops.yaml`
(`server.url`, for example `https://kedgeops.example.org:8443`), then:

    systemctl enable kedgeops-agent
    KEDGEOPS_TOKEN='<the token>' kedgeops-agent init
    systemctl start kedgeops-agent

Run `enable` **before** `init`, as shown. Doing it afterwards changes a watched directory and raises an alert.

`init` records the current state of the machine as its **baseline**: ports, firewall, SSH keys and files as
they are now. Make sure the machine is in the state you consider correct before you enrol it. The host appears
in the console within a minute.

`kedgeops-agent check` validates the configuration. Which files are watched, the check interval and the egress
limits are in `/etc/kedgeops/kedgeops.yaml`, with comments.

## 4. Using the console

**Fleet** lists every host with its status:

| Status | Meaning |
| --- | --- |
| IN SYNC | nothing differs from the baseline |
| MINOR DRIFT / DRIFT | something differs: see *Incidents* |
| BRAKED | outbound traffic is being slowed down |
| OFFLINE | the agent has not been heard from recently |

**Incidents** lists what the agents found, most serious first (CRITICAL, HIGH, MEDIUM, LOW), with the score and
the probable cause when KedgeOps can link two events (for example a new SSH key followed by unusual traffic).
For each open incident you decide:

- **Approve into baseline**: the change is legitimate (you installed it). It becomes part of the baseline.
  For the firewall, the whole ruleset is approved.
- **Close without approving**: you have seen it and will leave it; it will not be reported again.
- For braked traffic: **Release brake** (the destination is allowed again, with a fresh allowance),
  **Block IP (DROP)** (cut it completely) or **Approve & Whitelist** (the destination is normal, allow it).

A brake never expires by itself: a person has to decide.

**Host page** shows the baseline (ports, SSH keys, firewall, watched files), the egress whitelist, the
active brakes and the asset inventory.

### Egress: LEARNING and PROTECT

Every host starts in **LEARNING**: the agent observes which programs talk to which destinations and only
raises alerts. The fleet shows how far it has got ("day 3 of 7") and then **ready to review**. That is only a
reminder: the switch to PROTECT is never automatic. Open the host, *Egress whitelist*, **review the list** and
untick anything you do not recognise, then press *Approve selected and enable PROTECT*.

The period is `learning_days`, under `egress:` in `/etc/kedgeops/kedgeops.yaml` (7 by default; restart the agent
after a change). Make it long enough to include traffic that happens rarely, such as a monthly backup. It starts again
from day 1 when a host goes back to LEARNING.

In **PROTECT**, traffic to approved destinations flows normally. Traffic to unknown destinations has a small
allowance; beyond it, the flow is slowed to 10 KB/s and an incident appears. Backup tools (restic, borg, rsync,
pg_dump) are only reported, never slowed: edit `alert_only_processes` in the configuration to add your own.
Remote administration (Tailscale, DNS, the gateway and SSH replies) is never slowed, so you cannot lock
yourself out.

You can go back to LEARNING at any time from the host page.

### Asset inventory

The *Asset inventory* tab of a host lists what is installed and running on it:

- packages, with a search box;
- systemd services, whether they start at boot and whether they run now;
- the programs that services run, with the package each one comes from. "no package" means that no Debian package
  contains that file: normal for software installed by hand, worth a look otherwise;
- Docker containers: name, image, state and ports;
- language runtimes and OpenSSL, with their versions.

The agent sends it shortly after it starts, once a day and after packages change. *Refresh* asks for a new one, which
arrives within a minute. If a part could not be read, the page says which. Incidents also show the package or service
involved, when it is known; this does not change their score.

The agent only reads: it runs none of the programs it finds. Of a container it never collects environment variables,
commands, labels or mounts, where secrets are often kept. The inventory goes to your server and nowhere else.

**Download SBOM** saves the inventory as a CycloneDX 1.5 JSON file (software bill of materials), a format that
vulnerability scanners and asset management tools can read. KedgeOps itself does not look for known vulnerabilities.

The inventory is on by default. To change it, add this section to `/etc/kedgeops/kedgeops.yaml` and restart the agent
(the values shown are the defaults):

    inventory:
      enabled: true
      interval: 24h         # at least 1h
      docker_socket: ""     # empty: found by itself; "none": leave containers out; or an absolute path

`kedgeops-agent inventory`, as root, prints the same information on the machine (`-json` for the full data).

### Updates and reboots

- After `apt upgrade`, changes to files that belong to a package are recognised and ranked lower. Changes to
  `sudoers`, `passwd`, `shadow`, SSH keys and public ports are never lowered.
- For 3 minutes after a boot the agent holds differences back, because services are still starting.
  Whatever still differs afterwards is reported.
- Brakes survive a reboot: they are applied again as soon as the agent starts.

## 5. Notifications

*Notifications* in the console lets you add up to 20 channels: **Telegram**, **webhook** (JSON, or plain
text for Slack, Mattermost and Discord) and **email** (SMTP). For each channel you choose the minimum severity,
the alert types (drift, outbound traffic, host unreachable) and the hosts.

- Use *Send test* after creating a channel.
- *History* lists every attempt of the last 90 days: sent, failed and to be tried again, or given up after six
  attempts, with the reason.
- Only new incidents are sent. Alerts that arrive close together are grouped into one message, at most one every 30 seconds per
  channel.
- Secrets (bot token, webhook URL, SMTP password) are stored encrypted and never shown again. A signed webhook
  carries `X-KedgeOps-Signature: sha256=HMAC(secret, timestamp + "." + body)` and `X-KedgeOps-Timestamp`.
- **Host unreachable**: choose that type to be told when an agent has been silent for longer than a threshold
  (default 5 minutes) and when it returns. Set the threshold on the same page.
- Alert text contains host names and file paths and leaves your network: choose channels you trust. If you
  change the server passphrase, re-enter the channel secrets.

Set the **Console address** on that page if you want each alert to contain a link.

## 6. Maintenance

**Certificates.** Agent certificates last one year and renew themselves 30 days before expiry. An agent that
stayed off for more than a year must be enrolled again. The server certificate is replaced with

    runuser -u kedgeops-server -- env KEDGEOPS_KEY_PASSPHRASE="$(cat /etc/kedgeops-server/passphrase)" \
        kedgeops-server renew-cert -data /var/lib/kedgeops-server

The running server picks the new certificate up without a restart, and agents are not affected. The server
logs a warning during the last 30 days.

**Remove a host.** On the machine, `apt purge kedgeops-agent` removes the agent, its data and any brake in place. Then
open the host in the console, *Revoke this host* at the bottom of the page, and type its name to confirm. From the server:

    runuser -u kedgeops-server -- kedgeops-server hosts  -data /var/lib/kedgeops-server
    runuser -u kedgeops-server -- kedgeops-server revoke -data /var/lib/kedgeops-server <id or hostname>

The server stops accepting that host at once and removes it from the fleet. This cannot be undone: to bring the machine
back, enrol it again. Its past incidents stay under *Incidents*, *All*. If you revoke a host without removing its agent,
the agent keeps running and a brake already applied stays.

**Operator password.** In the console, open *Password*, enter the current password and the new one (12
characters or more). Changing it signs everyone out, including you. If you have lost it, set a new one from
the server, as root; the sessions opened with the old password end at once and the server keeps running:

    runuser -u kedgeops-server -- env KEDGEOPS_ADMIN_PASSWORD='<new password>' \
        kedgeops-server passwd -data /var/lib/kedgeops-server

**Two-factor sign-in.** With it on, the console asks for a 6-digit code from an authenticator app (Google
Authenticator, Authy, 1Password, Aegis...) after the password. Open *Two-factor*, scan the QR code, type the code
the app shows, and save the eight recovery codes that appear: they are shown once and each works one time. To turn
it off, the same page asks for the password and a code. Each code can be used once, so wait for the next one if
the console refuses a code you just used. If you lose the phone and the recovery codes, turn it off from the
server, as root, and set it up again:

    runuser -u kedgeops-server -- kedgeops-server 2fa-off -data /var/lib/kedgeops-server

If the server passphrase is changed while two-factor is on, the console refuses to sign in (it cannot read the
secret) and says so; run the same command. Backups include the two-factor settings.

**Back up the server.** The backup holds the keys of the certificate authority and the database. It can be
made while the server runs:

    runuser -u kedgeops-server -- kedgeops-server backup -data /var/lib/kedgeops-server -out /var/backups/kedgeops.tar.gz

The file is private (mode 600). The **passphrase is not inside it** and the backup cannot be used without it:
keep the passphrase somewhere else, safe, and keep both. Do this regularly and before every upgrade.

**Restore.** On the server machine, with the package installed. The restore goes into an empty data directory
and refuses to overwrite existing data, so move the old one away first. Run it as root, then give the files
back to the service user:

    systemctl stop kedgeops-server
    mv /var/lib/kedgeops-server /var/lib/kedgeops-server.old
    kedgeops-server restore -data /var/lib/kedgeops-server -in /var/backups/kedgeops.tar.gz
    chown -R kedgeops-server:kedgeops-server /var/lib/kedgeops-server
    systemctl start kedgeops-server

The file `/etc/kedgeops-server/passphrase` must hold the same passphrase as when the backup was made. Agents
keep working: they trust the same certificate authority. Delete `/var/lib/kedgeops-server.old` when you are
sure the restored server is right.

**Old data.** Once a day the server deletes incidents closed more than 365 days ago, together with old command
records, expired enrolment tokens and old baseline versions (the newest three stay). The history of notifications goes back 90 days. Open incidents are never
deleted. To keep a different period, override the start command with `systemctl edit kedgeops-server`
(`0` keeps everything):

    [Service]
    ExecStart=
    ExecStart=/usr/bin/kedgeops-server serve -data /var/lib/kedgeops-server -listen :8443 -retention-days 730

(use `/usr/local/bin` if you installed with the script). The database file does not shrink when data is
deleted; the freed space is reused. Each agent also drops delivered events older than 30 days by itself.

**Useful agent commands** (as root):

    kedgeops-agent diff             # what differs from the baseline now (exit status 2 if anything)
    kedgeops-agent inventory        # packages, services, containers and runtimes on this machine
    kedgeops-agent egress list      # mode, braked flows, learned destinations
    kedgeops-agent egress release <id>

**Logs:** `journalctl -u kedgeops-server` and `journalctl -u kedgeops-agent`.

**Upgrade:** with the apt repository, `sudo apt update && sudo apt install --only-upgrade kedgeops-server kedgeops-agent`
(the service restarts by itself). With a downloaded file, `apt install ./<package>.deb`. With the script, run it again and then `systemctl restart kedgeops-server` (or `kedgeops-agent`). Your configuration
and data are kept. Back up first, and update the server before the agents.

## 7. Uninstall

Installed from the packages:

    sudo apt remove kedgeops-agent      # stops the service, removes the programs, keeps configuration and data
    sudo apt purge kedgeops-agent       # also removes /etc/kedgeops and /var/lib/kedgeops

    sudo apt remove kedgeops-server
    sudo apt purge kedgeops-server      # DELETES the server data: database, keys, passphrase file, service user

**`purge` on the server destroys the certificate authority and the history of every host, and cannot be
undone. Make a backup (see *Maintenance*) and keep the passphrase first if you might need them.** Remove the agents
first if they will not be used with another server.

Installed with the script, on an agent:

    systemctl disable --now kedgeops-agent
    rm -f /etc/systemd/system/kedgeops-agent.service /usr/local/bin/kedgeops-agent
    rm -rf /etc/kedgeops /var/lib/kedgeops /usr/local/share/doc/kedgeops
    nft delete table inet kedgeops 2>/dev/null
    systemctl daemon-reload

and on the server:

    systemctl disable --now kedgeops-server
    rm -f /etc/systemd/system/kedgeops-server.service /usr/local/bin/kedgeops-server /usr/local/bin/kedgeops
    rm -rf /var/lib/kedgeops-server /etc/kedgeops-server /etc/sysusers.d/kedgeops-server.conf /usr/local/share/doc/kedgeops
    userdel kedgeops-server
    systemctl daemon-reload

## Limits you should know about

- KedgeOps reduces the damage of an exfiltration but cannot prevent every leak: the first megabytes of a new
  flow can leave before the brake takes hold (5 to 20 MB in our tests on a 1 Gbit/s link).
- It does not look inside encrypted traffic and does not scan for malware: it reports what *changed* and where
  data *goes*.
- It is a security aid, not a guarantee (see the licence).
- Supported: Linux x86_64, Ubuntu 22.04+ and Debian 12+. Kernel 5.15 has not been tested; newer kernels have.
- The server is a single instance, with an embedded database, meant for up to around 100 hosts.

## Getting help

Open an issue on this repository, without secrets, passphrases or tokens in it. Say which version you run
(`kedgeops-agent version`) and include the relevant lines of `journalctl`.
