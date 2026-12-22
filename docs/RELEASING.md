# Making a release

A release is a pair of `.deb` files, one for Pop!_OS 26.04 and one for 24.04, that testers download from the repository's **Releases** page and
install with a double-click. GitHub builds it; nobody needs a terminal to install it.

## One-time setup: let GitHub read the engines

MusicBrew is built from this repository plus four linked ones (SpaceBrew, VoxBrew, LevelBrew, TuneBrew). Three
of those are private, and GitHub's build machine can only read this one by itself. It needs a key for the others.

1. On GitHub: your picture (top right) > **Settings** > **Developer settings** > **Personal access tokens** >
   **Fine-grained tokens** > **Generate new token**.
2. Name it `MusicBrew release build`. Pick an expiry (a year is fine; GitHub emails you before it runs out).
3. **Repository access** > **Only select repositories**: choose `MusicBrew`, `space-brew`, `vocal-synth`,
   `level-brew` and `tune-brew`.
4. **Permissions** > **Repository permissions** > **Contents**: **Read-only**. Nothing else.
5. **Generate token** and copy it.
6. In the MusicBrew repository: **Settings** > **Secrets and variables** > **Actions** > **New repository
   secret**. Name: `ENGINES_TOKEN`. Paste the token. **Add secret**.

Optional, for Dropbox sync in released builds: on the same page, the **Variables** tab > **New repository
variable**, name `DROPBOX_APP_KEY`, value the app key from Dropbox's developer site.

## Making a release

Releases are numbered like `0.1.0`. The last number goes up for fixes, the middle one for new features.

**Change the number in the `VERSION` file** on the `main` branch (it holds one line, for example `0.1.4`) and
push. That is all: GitHub builds the `.deb` files, makes the release and its tag, and attaches the files.
On the website: open `VERSION`, press the pencil, change the number, **Commit changes**.

About five minutes later the release is out. Progress shows under the **Actions** tab. Nothing happens if the
number is one that was already released.

Each release carries every file twice: once with the version in its name, and once without
(`musicbrew_pop-os-26.04_amd64.deb`). The README's download links point at the second kind through
`releases/latest/download/...`, so they always fetch the newest release and never need editing.

The AppImage for Bazzite and the Ayaneo is paused: releases from 0.5.1 on do not carry it. The script that made it
is still there (`tools/packaging/make_appimage.sh`) for when it is picked up again.

Making a release by hand still works too: a tag like `v0.1.4`, pushed or made on the **Releases** page.

## How installed copies update

MusicBrew updates itself (`src/app/Updater.cpp`). When it starts, a copy installed from a `.deb` asks GitHub for
the newest release (`api.github.com/repos/adinwalls/MusicBrew/releases/latest`; nothing else is sent). If that is
newer and has a file named `musicbrew_<version>_pop-os-<this system's version>_amd64.deb`, a line above the status
bar offers it. **Update** downloads the file, checks its size and the SHA-256 fingerprint GitHub lists for it, and
runs `pkexec apt-get install -y <file>`: the system's own password prompt, then apt. **Restart now** closes
MusicBrew (asking about unsaved work as usual) and starts the new version. Settings has a switch for the check at
start and a **Look now** button.

So a release needs nothing extra: publishing it, with the file names the build already uses, is the announcement.
Do not rename the versioned `.deb` files, or installed copies stop seeing new versions.

A copy built from source (not in `/usr/bin`) does not look for updates.

## Updates through Pop!_OS's own updater (made ready, not switched on)

This is a second, older route, and it is not needed now that MusicBrew updates itself. It stays dormant unless
the four things below are put in place.

Once this is set up, a computer that has MusicBrew gets each new version through Pop!_OS's own updates, the
same way it gets everything else. Nobody downloads a file again.

How it works: every release, GitHub writes a short signed list ("the newest MusicBrew is 0.1.6, here is the
file") and publishes it to a small service on Cloudflare (`cloud/`). Each `.deb` tells Pop!_OS that address and
carries the public half of the signing key, so the computer can check the list is really from us. The packages
themselves stay on GitHub Releases; the service passes requests for them on.

It needs four things, once. Until all four are there, releases work exactly as before and nothing is announced.

1. **A signing key.** On your own computer:
   ```bash
   gpg --quick-generate-key "MusicBrew updates" ed25519 sign never
   ```
   ```bash
   gpg --armor --export "MusicBrew updates" > key.asc
   ```
   ```bash
   gpg --armor --export-secret-keys "MusicBrew updates"
   ```
   The first makes the key (leave the passphrase empty: GitHub has to use it unattended). The second writes the
   public half to `key.asc`. The third prints the private half: add it as a repository secret named
   `APT_SIGNING_KEY` (**Settings** > **Secrets and variables** > **Actions**). Paste it only there. Keep a copy
   somewhere safe: if it is lost, computers that already have MusicBrew can no longer update by themselves.
2. **The public half in the repository**, as `packaging/updates/key.asc`.
3. **The address**, as one line in `packaging/updates/url`, ending in `/apt`. Either the service's own address
   (`https://musicbrew.<your name>.workers.dev/apt`) or a name of your own pointed at it in Cloudflare. Choose
   with care: every installed copy remembers this address.
4. **Cloudflare's permission to publish**, as two more repository secrets: `CLOUDFLARE_ACCOUNT_ID` (on the
   Cloudflare dashboard's home page) and `CLOUDFLARE_API_TOKEN` (Cloudflare: **My Profile** > **API Tokens** >
   **Create Token** > the **Edit Cloudflare Workers** template).

Someone who would rather not get updates deletes `/etc/apt/sources.list.d/musicbrew.sources`.

## What the build does

`.github/workflows/release.yml`, once on a fresh Ubuntu 26.04 machine and once on 24.04 (what each Pop!_OS is built on;
a `.deb` only installs on the version it was built for, so each file has the version in its name):

1. fetches the code and the four engines;
2. builds MusicBrew with the tag's version number (it shows under the gear, **About and credits**);
3. runs the engine tests, and stops if any fail;
4. packages the `.deb`, installs it on the build machine, checks the program and its kits are in place and starts it once;
5. attaches the `.deb` to the release.

To try the build without releasing: **Actions** > **Release** > **Run workflow**. The `.deb` is left on that
run's page under **Artifacts**.

## What is in the .deb

| Where | What |
|---|---|
| `/usr/bin/musicbrew` | the program |
| `/usr/share/musicbrew/` | drum kits, grooves and the demo |
| `/usr/share/applications/musicbrew.desktop` | the launcher entry |
| `/usr/share/icons/hicolor/` | the icon |
| `/usr/share/doc/musicbrew/` | copyright and third-party credits |

It depends on Qt 6, PipeWire, libsndfile and libsamplerate from Pop!_OS's own repositories, which `apt`
installs by itself.

## Building the .deb by hand

```bash
cmake -S . -B build -G Ninja -DMB_RELEASE_VERSION=0.1.0
cmake --build build
cd build && cpack
```
