# AGENTS.md

## Mockup

The launcher has a mockup: the artifact "Box-Karussell – SNES: SFC-Box quer", https://claude.ai/artifact/NZJNUytpjXhq4NH72Cs79a (slug `ae926ad9-7a18-4369-9054-eb7d51386269`). It draws the screen as the device does, so keep it up to date with the code: a change to what the launcher shows or how it behaves goes into the mockup too. Ideally change the mockup first and the code after it.

The artifact is made from the Design canvas type, and its page is `project/Main.dc.html`. Read it with `read_file`, change a copy and publish it with `publish_files` in `patch` mode on the live version.

## Builds and releases

- When the user asks for a build, make a test build in WSL, as described in "Building a test build", and leave its zips in `releases/` of the project. A test build is neither tagged nor published.
- Publish a release only when the user asks for a release, as described in "Publishing a release".

## Building a test build

Test builds are built with the `ghcr.io/anzz1/miyoomini-toolchain` image, the same as in CI. Docker only runs in WSL, so call it with `wsl -d Debian -- ...`. Git Bash and PowerShell have no `docker`. Call `wsl` from PowerShell, because Git Bash rewrites `/mnt/c/...` arguments into Windows paths. In Git Bash, set `MSYS_NO_PATHCONV=1` first.

Don't build in the Windows checkout. `core.autocrlf=true` checks out shell scripts with CRLF, and the build then fails with `./make.sh: not found`. That run also leaves gitignored `.o`/`.so` files in `src/` and `third-party/`, so delete them. Build a fresh LF clone instead. The clone only contains committed changes, so commit first.

A test build is named with a word instead of the day's number, e.g. `cyclone`, so it can't be taken for a release. Pick a word that isn't in `releases/` yet. Save this as a script and run it in WSL from the repository root, e.g. `wsl -d Debian -- sh /mnt/c/.../build.sh`:

```sh
SRC=$PWD
BUILD=$HOME/box-os-build   # not /tmp: a tmpfs that is wiped when WSL shuts down
IMAGE=ghcr.io/anzz1/miyoomini-toolchain:latest
DOT=cyclone                # the word that names this test build

# the container writes as root, so remove an old build from a container
[ -d "$BUILD" ] && docker run --rm -v "$HOME":/host-home "$IMAGE" rm -rf /host-home/box-os-build

git -c safe.directory='*' -c core.autocrlf=false clone -q "$SRC" "$BUILD"

docker run --rm -v "$BUILD":/root/workspace/box-os "$IMAGE" /bin/bash -c \
	"source /root/.bashrc && cd /root/workspace/box-os && make RELEASE_DOT=$DOT"

cp -n "$BUILD"/releases/*.zip "$SRC/releases/"
```

The build takes a few minutes and writes about 5000 lines, so run it in the background with the output going to a log. The build succeeded if it exits with 0 and the log ends with `echo "box-os-<yyyymmdd>-<word>" > ./build/latest.txt`.

The output is `releases/box-os-<yyyymmdd>-<word>-base.zip` and `-extras.zip`. `releases/` is gitignored.

To check the contents: in the base zip the system sits in a nested archive, `miyoo354/app/MiniUI.zip`. Debian in WSL has no `unzip`, so use PowerShell's `System.IO.Compression.ZipFile` instead.

## Publishing a release

CI builds only when a tag named `<yyyymmdd>-<n>` is pushed, e.g. `20261207-0`. It builds the tagged commit and publishes the GitHub release `box-os-<yyyymmdd>-<n>` with the base and extras zips. The name comes from the tag, not from the day the build runs. Pushing a branch builds nothing, so test a change with a test build.

Push `main` first, so the tagged commit is on it. Number the day's releases from 0: `git ls-remote --tags origin "<yyyymmdd>-*"` lists the ones already taken. Then tag and push only that tag:

```sh
git tag 20261207-0
git push origin 20261207-0
```

Don't use `git push --tags`: every date tag that reaches GitHub starts a build and a release. If the build fails, the tag stays without a release. Delete it on GitHub and locally (`git push origin :refs/tags/<tag>`, `git tag -d <tag>`), fix the cause and tag again.
