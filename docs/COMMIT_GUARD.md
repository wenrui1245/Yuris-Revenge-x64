# Commit guard

`tools/hooks/` holds git hooks that stop personal data, secrets and game binaries from
entering a commit or reaching GitHub. Anything committed stays in history even after a later
commit deletes it, so the check runs before the commit exists.

## Setup, once per clone

```sh
git config core.hooksPath tools/hooks
git config user.email <id>+<login>@users.noreply.github.com
```

Then list your own personal strings in `.git/info/private-strings`, one per line: real
name, personal email addresses, machine and host names. The file lives inside `.git/`, so it
is never tracked. Each entry matches as a whole word, ignoring case.

## What each hook checks

| Hook | Runs `guard.sh` | Checks |
|---|---|---|
| `pre-commit` | `staged` | Added lines in the index, staged file names and contents, author and committer email |
| `commit-msg` | `message <file>` | The commit message |
| `pre-push` | `push` | Every commit being pushed: author and committer email, messages, added lines |

The push check repeats the others so a commit made without the hooks is still caught
before it leaves the machine.

## What it blocks

- **Email addresses**, except GitHub no-reply addresses, `noreply@…` and `git@github.com`.
- **Author or committer email** that is not a no-reply address.
- **Home-directory paths** (`/home/<name>`, `/Users/<name>`, `C:\Users\<name>`), which leak
  user names. Write `~` or a path relative to the repo instead.
- **Mount-point paths** (`/mnt/<x>`, `/media/<x>`, `/run/media/<x>`, `/Volumes/<x>`), which
  describe one machine's disks. Name the location generically, such as "the Steam library".
- **Secrets**: private-key blocks and GitHub, Anthropic, OpenAI, AWS, Slack and Google
  token shapes.
- **Secret-looking file names**: `.env*`, `id_rsa` and friends, `credentials*`, `*.pem`,
  `*.key`, `*.p12`, `*.pfx`, `*.keystore`.
- **Windows executables** (any staged file starting `MZ`), whatever their name: the game
  and the compiler never go in the repo.
- **Private strings** from `.git/info/private-strings`.

A blocked commit means removing the data, never `--no-verify`. A false positive gets the
pattern fixed in `guard.sh`, in its own commit.

## Tool tests

After `guard.sh` passes, `pre-commit` runs `tool-tests.sh`: a commit that changes a Python
file under `tools/` must pass the tool test suite (`python -m unittest discover -s tools`),
the same suite the Tool tests workflow runs on every push. A failing suite blocks the commit
until it is fixed, never `--no-verify`.

### Windows interpreter selection

The default is `.venv/Scripts/python.exe`, then `uv run python`, then `python3`.
An explicit interpreter can be selected for this clone without changing the tests:

```powershell
git config --local yr.toolTestsPython C:/path/to/python.exe
```

Use a trusted interpreter with the tool dependencies installed. An invalid selection
fails the hook; it never skips the suite or silently falls back. To restore automatic
selection, run `git config --local --unset yr.toolTestsPython`.

When using a virtual environment's matching base interpreter, its existing dependencies
can be retained with `git config --local yr.toolTestsPythonPath C:/path/to/venv/Lib/site-packages`.
This prepends that trusted directory to `PYTHONPATH` for the suite; the base interpreter
must match the virtual environment's Python version and ABI. Unset the same key to restore
the inherited module path. Missing dependencies remain errors, not skipped checks.

An executable carrying a Windows Low mandatory integrity label starts Low-integrity
children even from a normal terminal. Git's MSYS helpers can then fail to create
`BaseNamedObjects` with `NtCreateDirectoryObject ... 0xC0000022`. Select a normal-integrity
interpreter rather than disabling hooks, granting administrator rights or changing system
permissions. A successful standalone run is not a substitute for the hook's full suite.

The guard drains each staged blob once while retaining only its first two bytes for the
executable check. Secret matching likewise consumes its complete input. These per-commit
reads avoid early pipe closure, preserve producer errors and do not add game-frame work;
temporary blob files would add filesystem I/O without avoiding the required read.
