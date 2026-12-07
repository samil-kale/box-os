# AGENTS.md

## Building a release

Releases are built with the `ghcr.io/anzz1/miyoomini-toolchain` image, the same as in CI. Docker only runs in WSL, so call it with `wsl -d Debian -- ...`. Git Bash and PowerShell have no `docker`. Call `wsl` from PowerShell, because Git Bash rewrites `/mnt/c/...` arguments into Windows paths. In Git Bash, set `MSYS_NO_PATHCONV=1` first.

Don't build in the Windows checkout. `core.autocrlf=true` checks out shell scripts with CRLF, and the build then fails with `./make.sh: not found`. That run also leaves gitignored `.o`/`.so` files in `src/` and `third-party/`, so delete them. Build a fresh LF clone instead. The clone only contains committed changes, so commit first.

Save this as a script and run it in WSL from the repository root, e.g. `wsl -d Debian -- sh /mnt/c/.../build.sh`:

```sh
SRC=$PWD
BUILD=$HOME/box-os-build   # not /tmp: a tmpfs that is wiped when WSL shuts down
IMAGE=ghcr.io/anzz1/miyoomini-toolchain:latest

# the container writes as root, so remove an old build from a container
[ -d "$BUILD" ] && docker run --rm -v "$HOME":/host-home "$IMAGE" rm -rf /host-home/box-os-build

git -c safe.directory='*' -c core.autocrlf=false clone -q "$SRC" "$BUILD"

# the makefile numbers the day's releases by counting ./releases, which is empty in the clone
DOT=$(find "$SRC/releases" -maxdepth 1 -regex ".*/box-os-$(date +%Y%m%d)-[0-9]+-base\.zip" | wc -l)

docker run --rm -v "$BUILD":/root/workspace/box-os "$IMAGE" /bin/bash -c \
	"source /root/.bashrc && cd /root/workspace/box-os && make RELEASE_DOT=$DOT"

cp -n "$BUILD"/releases/*.zip "$SRC/releases/"
```

The build takes a few minutes and writes about 5000 lines, so run it in the background with the output going to a log. The line `find: './releases/.': No such file or directory` at the start is harmless. The build succeeded if it exits with 0 and the log ends with `echo "box-os-<yyyymmdd>-<n>" > ./build/latest.txt`.

The output is `releases/box-os-<yyyymmdd>-<n>-base.zip` and `-extras.zip`. `releases/` is gitignored. Give a test build a word suffix instead of the number, e.g. `box-os-<yyyymmdd>-cyclone-base.zip`, so it isn't counted for the next number.

To check the contents: in the base zip the system sits in a nested archive, `miyoo354/app/MiniUI.zip`. Debian in WSL has no `unzip`, so use PowerShell's `System.IO.Compression.ZipFile` instead.

## Publishing a release

CI builds only when a tag named `<yyyymmdd>-<n>` is pushed, e.g. `20261207-0`. It builds the tagged commit and publishes the GitHub release `box-os-<yyyymmdd>-<n>` with the base and extras zips. The name comes from the tag, not from the day the build runs. Pushing a branch builds nothing, so test a change with the local build above.

Push `main` first, so the tagged commit is on it. Number the day's releases from 0: `git ls-remote --tags origin "<yyyymmdd>-*"` lists the ones already taken. Then tag and push only that tag:

```sh
git tag 20261207-0
git push origin 20261207-0
```

Don't use `git push --tags`: every date tag that reaches GitHub starts a build and a release. If the build fails, the tag stays without a release. Delete it on GitHub and locally (`git push origin :refs/tags/<tag>`, `git tag -d <tag>`), fix the cause and tag again.
