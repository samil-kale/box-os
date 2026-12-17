# AGENTS.md

## Mockup

The launcher's mockup is the artifact https://claude.ai/artifact/NZJNUytpjXhq4NH72Cs79a (slug `ae926ad9-7a18-4369-9054-eb7d51386269`, Design canvas type, page `project/Main.dc.html`). It draws the screen as the device does. Keep it in step with the code: every change to what the launcher shows or does goes into it too, ideally into the mockup first and into the code after. To change it, read the page with `read_file` and publish the edited copy with `publish_files` in `patch` mode on the live version.

## Titles

The title in the pill at the top left is always uppercase: the system's name, "Settings" and every page added later, and the game's name in the in-game menu. `blitTitle()` in `src/miniui/main.c` and `ShowMenu()` in `src/libmmenu/mmenu.c` uppercase it, the mockup's title pill too, so draw new titles through them.

## Test builds

When the user asks for a build, make a test build. It goes to `releases/` and is neither tagged nor published.

Build with the CI's image, `ghcr.io/anzz1/miyoomini-toolchain`, in WSL: Docker only runs there. Call `wsl -d Debian -- ...` from PowerShell. In Git Bash set `MSYS_NO_PATHCONV=1` first, or it rewrites `/mnt/c/...` arguments into Windows paths.

Don't build in the Windows checkout: `core.autocrlf=true` gives the shell scripts CRLF, so the build fails with `./make.sh: not found` and leaves gitignored `.o`/`.so` files in `src/` and `vendor/`, which have to be deleted. Build a fresh LF clone instead. It holds only committed changes, so commit first.

Debian's git can't clone the repository: git 2.48+ sets `extensions.relativeworktrees` in `.git/config` when a worktree is added with relative paths, and keeps it after the worktree is removed, but Debian's 2.47 refuses a repository with an extension it doesn't know. So the script has Windows' git, which WSL runs as `git.exe`, pack `HEAD` into a bundle and clones that.

Name the build with a word instead of the day's number, one not yet in `releases/`, e.g. `cyclone`. Run this script in WSL from the repository root, e.g. `wsl -d Debian -- sh /mnt/c/.../build.sh`:

```sh
SRC=$PWD
BUILD=$HOME/box-os-build   # not /tmp: a tmpfs that is wiped when WSL shuts down
IMAGE=ghcr.io/anzz1/miyoomini-toolchain:latest
DOT=cyclone                # the word that names this test build

# the container writes as root, so remove an old build from a container
[ -d "$BUILD" ] && docker run --rm -v "$HOME":/host-home "$IMAGE" rm -rf /host-home/box-os-build

# Debian's git can't read the repository, Windows' git packs HEAD into a bundle to clone
git.exe -C "$(wslpath -w "$SRC")" bundle create .git/box-os.bundle HEAD
git -c core.autocrlf=false clone -q "$SRC/.git/box-os.bundle" "$BUILD"
rm -f "$SRC/.git/box-os.bundle"

docker run --rm -v "$BUILD":/root/workspace/box-os "$IMAGE" /bin/bash -c \
	"source /root/.bashrc && cd /root/workspace/box-os && make RELEASE_DOT=$DOT"

cp -n "$BUILD"/releases/*.zip "$SRC/releases/"
```

It takes a few minutes and writes about 5000 lines, so run it in the background with a log. It succeeded if it exits with 0 and the log ends with `echo "box-os-<yyyymmdd>-<word>" > ./build/latest.txt`. The output is `releases/box-os-<yyyymmdd>-<word>-base.zip`; `releases/` is gitignored. In the base zip the system is a nested archive, `miyoo354/app/MiniUI.zip`. Debian in WSL has no `unzip`, so read it with PowerShell's `System.IO.Compression.ZipFile`.

## Releases

Publish a release only when the user asks for one. CI builds only on a pushed tag `<yyyymmdd>-<n>`, e.g. `20261207-0`, and publishes the tagged commit as the GitHub release `box-os-<yyyymmdd>-<n>` with the zip, named after the tag, not after the day of the build. Pushing a branch builds nothing.

The launcher's update (*Settings › Update*, `Update_*` in `src/miniui/main.c`) reads `releases/latest` of GitHub's API: it takes the tag as `<yyyymmdd>-<n>`, compares it with `version.txt` and downloads the asset ending in `-base.zip`, checked against its `digest`. Keep the tag format, the zip's name and the `miyoo354` folder in it, or installed systems no longer update. A release marked as pre-release is not `latest`.

Every release has a changelog: the message of its annotated tag, which CI puts above the build summary in the release's text. Write it in English for the people who install the system: summarize the commits since the last release tag (`git log $(git describe --tags --abbrev=0 --match '[0-9]*-[0-9]*')..HEAD`) under `### Added`, `### Changed` and `### Fixed`, and leave out empty sections and what users don't notice, such as refactoring, CI and documentation. Before the first release there is no such tag: ask the user where the changelog starts.

Push `main` first, so the tagged commit is on it. Number the day's releases from 0 (`git ls-remote --tags origin "<yyyymmdd>-*"` lists the ones taken), then tag with the changelog as message and push only that tag:

```sh
git tag -a 20261207-0 --cleanup=whitespace -F - <<'EOF'
### Fixed
- ...
EOF
git push origin 20261207-0
```

`--cleanup=whitespace` keeps the headings: the default, `strip`, drops every line that starts with `#`. A tag without a message fails CI before the build.

Never use `git push --tags`: every date tag that reaches GitHub starts a release. If the build fails, the tag stays without a release: keep its changelog (`git tag -l --format='%(contents)' <tag>`), delete the tag on GitHub and locally (`git push origin :refs/tags/<tag>`, `git tag -d <tag>`), fix the cause and tag again with the changelog. If only the upload of the zip fails, the release exists without it: delete the release with its tag (`gh release delete <tag> --cleanup-tag --yes`, `git tag -d <tag>`) and tag again the same way.
