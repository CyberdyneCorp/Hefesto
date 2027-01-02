# Using git with Hefesto layouts

Magic cells (`.mag`) are text, so git can store them, but a line-based diff or merge of a layout is hard to read and can produce a wrong layout without a conflict. Hefesto adds a layout diff and a layout merge that git calls for `.mag` files. Nothing here is needed to edit layouts: git is optional.

## Set up a repository

In the repository, once per clone:

```sh
hefesto-cli git setup
```

This adds one line to `.gitattributes` (`*.mag diff=hefesto merge=hefesto`), one to `.gitignore` for Hefesto's per-user files, and the driver entries to the repository's git configuration. Every change is printed, and running it again changes nothing. Commit `.gitattributes` and `.gitignore`; the driver entries are not part of the repository, so each person runs the command in their own clone.

`hefesto-cli git setup --global` writes the driver entries to your user configuration instead, for all your repositories. `hefesto-cli` must be on the `PATH` that git sees.

## See what changed

`git diff` and `git show --ext-diff` print the layout differences: paint per layer, instances, labels, ports and properties, with coordinates in lambda. Timestamps, and the areas marked for a design-rule check, are not a difference; `--metadata` lists them. Git compares one file at a time, so a changed subcell appears under its own file.

Without git:

```sh
hefesto-cli diff old/inv.mag new/inv.mag
hefesto-cli diff --scope hier --json report.json old/top.mag new/top.mag
```

The exit status is 0 for no layout difference, 1 for differences and 2 for an error.

In a desktop session, the `diff` command also takes a committed version: `diff git:<revision>:<path> [<cell>]`, for example `diff git:HEAD~1:cells/inv.mag inv`.

- The path starts at the session's working directory, not at the repository's top.
- With `-scope hier` or `-scope flat`, subcells are read at the same revision.
- git 2.25 or later is needed.
- `hefesto-cli` has no git service, so `git:` sides work only where the desktop installs one. Scripts, key macros, plugins and agents cannot use them.

## Merge

`git merge`, `git rebase` and `git cherry-pick` call `hefesto-cli merge` for `.mag` files. Edits in different places are combined. Where both sides changed the same place on the same plane, or the same instance, label or property, the merged file keeps **your** version (ours), git reports a conflict, and the conflicts are listed in a file beside the cell: `inv.mag.conflicts.json`.

To resolve them:

1. Read the conflict lines git printed, or the `.conflicts.json` file.
2. Edit the cell so that it holds what you want. It opens in Hefesto and Magic as it is, because it has no conflict markers.
3. Delete the `.conflicts.json` file, then `git add` the cell and continue the merge.

Or take one side whole: `git checkout --ours inv.mag` or `git checkout --theirs inv.mag`.

During a rebase git swaps the sides: "ours" is the branch you rebase onto, and "theirs" is your own commit.

### The technology is needed to merge

Which layers conflict depends on the technology's planes, so the merge looks for the technology of the files in this order: `--tech`, the PDK of the enclosing `hefesto.project`, then the PDK store. If it is not found, or the two sides name different technologies, nothing is merged: the file keeps ours and there is one conflict for the whole cell. Install the PDK (`pdk install`) and merge again, or take one side whole.

Diff needs no technology. It compares paint by the layer names written in the file, so a contact, which Magic writes on more than one layer, can appear under each of them.

## Files changed by another program

A desktop session that has the file-versions service refuses to save over a file that another program (git, a sync tool, a second editor) changed since it was loaded: `COLLAB-SYNC-001`. The file is left as it is. `hefesto-cli` does not make this check.

If you then choose to keep your own version, Hefesto first copies the other program's version and tells you where. It does the same with the file it replaces when you resolve conflicts in the desktop. If the copy cannot be made, nothing is written. The copies are in:

- Linux: `~/.local/state/hefesto/replaced-files/` (or under `$XDG_STATE_HOME`)
- macOS: `~/Library/Application Support/Hefesto/ReplacedFiles/`

Each copy has a folder of its own and is named like `inv.mag.replaced`. To get it back, copy it over the cell's file. Hefesto never removes these copies, so delete old ones yourself. A plain save makes no copy. Neither does "Keep mine" when Hefesto asks as you return to its window: your next save then replaces the other version.

## Is it safe to open someone else's repository?

A repository's own configuration can name programs for git to run. When Hefesto reads a revision, it turns those off (file-system monitor, hooks, external diff and text filters, signature programs), allows no network transport, and only reads. A partial clone whose object is missing gives an error instead of a download.

This covers the git calls Hefesto makes. It does not change what your own `git` commands do in that repository.
