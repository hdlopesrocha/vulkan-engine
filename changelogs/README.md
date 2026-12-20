# Changelog conventions

One file per release tag, named `vX.Y.Z.md` after the tag it documents. Files
are written when the tag is cut and are not edited afterwards, except to correct
factual mistakes.

Releases `v0.0.1` through `v0.1.9` belong to the predecessor repository
[`hdlopesrocha/lithos-engine`](https://github.com/hdlopesrocha/lithos-engine).
Their files live here for continuity, but their compare links point to that
repository. `v0.2.0` starts a new repository history and continues after
lithos-engine `v0.1.9`.

## File structure

```markdown
# vX.Y.Z — YYYY-MM-DD

Changes since `vPREV` (N commits)

## Highlights

- **Short theme title.** One or two sentences on why it matters.

## Added

### Area

- Entry.

## Changed

## Removed

## Fixed

## Performance

## Documentation

## Build and tooling

[Full diff](https://github.com/hdlopesrocha/vulkan-engine/compare/vPREV...vX.Y.Z)
```

For `v0.1.x` releases, the footer points at the lithos-engine compare URL:

```markdown
[Full diff](https://github.com/hdlopesrocha/lithos-engine/compare/vPREV...vX.Y.Z)
```

`v0.0.1` is the first tagged release. It opens with
`Initial release (N commits)` and its footer links to the tree at the tag,
because there is no previous tag:

```markdown
[Full tree](https://github.com/hdlopesrocha/lithos-engine/tree/vX.Y.Z)
```

`v0.1.0` follows `v0.0.9` and opens with `Changes since \`v0.0.9\` (N commits)`.

`v0.2.0` crosses the repository boundary, and the two histories cannot be
compared. It opens with `Changes since \`v0.1.9\` (N commits)` and ends with:

```markdown
[Full tree](https://github.com/hdlopesrocha/vulkan-engine/tree/vX.Y.Z) · [Previous release: lithos-engine v0.1.9](https://github.com/hdlopesrocha/lithos-engine/releases/tag/v0.1.9)
```

### Section rules

- **Highlights** — always present. Three to six bullets, each led by a bold
  theme title, for the changes a user should know about first.
- **Added** — new features and subsystems. Group with `###` headings by area
  (rendering, scenes, tooling, ...) once a release has more than a handful of
  entries; other sections may use the same grouping when they grow large.
  Omit the section if empty.
- **Changed** — behaviour changes to existing features, new defaults, tuning.
- **Removed** — deleted features, subsystems and major dead code.
- **Fixed** — user-visible bugs and correctness fixes.
- **Performance** — optimisations with measured numbers when the commit or
  docs record them; never invent numbers.
- **Documentation** — new or substantially rewritten docs and reports.
- **Build and tooling** — build system, scripts, vendored dependencies, test
  harnesses.
- Omit any section, including its heading, when it has no entries.
- End every file with the compare link from the previous tag to this tag, using
  the repository that owns the range (see the boundary notes above); the first
  release links to the tree at its tag instead.

### Writing rules

- Summarise themes, not commit-by-commit history. One bullet may cover several
  commits; the 2,000-commit release should still read in a few minutes.
- Order sections by user impact: features first, internal cleanup last.
- Use present tense and the subsystem vocabulary already used in commit
  prefixes and docs (`raymarch`, `sdf`, `octree`, `water`, `vegetation`, ...).
- Do not list work in progress, disabled experiments, TODOs, branch-only work
  or anything not reachable from the release tag.
- Do not include commit hashes or author names; the compare link is the
  reference.
- Keep code identifiers, file paths and env vars in backticks.
- Mention a measured improvement only when it appears in the commit body or in
  committed docs, and quote it as measured (resolution, device, build type).
- Keep bullets to one or two sentences. Full sentences, no emoji.

## Release descriptions

Every release also has a `vX.Y.Z-description.md` file containing the GitHub
release description, normalized to one style across all releases: an
`<img ... />` screenshot on line 1, a blank line, then bullets of the form
`- **Theme** — one or two full sentences.` with no blank lines between them, and
no trailing whitespace. No heading is added because the tag is already in the
file name.

Each description ends, after a blank line, with a link to the full changelog on
`master`, so the short GitHub release body leads to the complete notes:

```markdown
[Full changelog](https://github.com/hdlopesrocha/vulkan-engine/blob/master/changelogs/vX.Y.Z.md)
```

The full changelog lives in this repository for every release, including the
lithos-engine ones, so the link always points here regardless of which
repository hosts the release.

- `v0.0.1`–`v0.1.9` come from the lithos-engine releases.
- `v0.2.0` onward come from the vulkan-engine releases.

Keep these files in sync with the GitHub release bodies. To correct one,
update both the release body and its snapshot, then verify with:

```sh
curl -sL "https://api.github.com/repos/hdlopesrocha/lithos-engine/releases?per_page=100"
curl -sL "https://api.github.com/repos/hdlopesrocha/vulkan-engine/releases?per_page=100"
```

## Writing a new release

1. Find the previous tag and the commits in the release:

   ```sh
   prev=$(git describe --tags --abbrev=0 vX.Y.Z^)
   git log --oneline --no-merges "$prev..vX.Y.Z"
   git rev-list --count "$prev..vX.Y.Z"
   git log -1 --format=%ad --date=short vX.Y.Z
   ```

   For `v0.0.x` and `v0.1.x`, run the same commands in the lithos-engine clone
   (`git -C ~/lithos-engine ...`). For `v0.2.0`, the previous tag is
   lithos-engine `v0.1.9`; the commit count is the new history from the initial
   commit through `v0.2.0`.

   `git describe` follows ancestry and can pick the wrong predecessor when a
   release line was rebased: `v0.0.9` follows `v0.0.8` in release order even
   though `v0.0.8` is not one of its ancestors. Take the previous tag from the
   release list above and use `git rev-list --count v0.0.8..v0.0.9` for the
   count.

2. Read the commit bodies for substantial changes (`git log -1 <hash>`) and
   check the diffstat for the release (`git diff --stat "$prev..vX.Y.Z"`).
   When a feature is unclear from the message, inspect its diff or the docs it
   added rather than guessing. For lithos-era releases, the GitHub release
   notes are the authoritative summary of what shipped.
3. Group commits into the sections above. Start with the highlights, then fill
   the remaining sections; drop empty ones.
4. Create `changelogs/vX.Y.Z.md` from the structure above. Use the tag's date,
   the previous tag's name and the commit count.
5. Proofread for duplicated entries, contradictions, invented metrics and
   release-range mistakes. Confirm the compare link resolves after the tag is
   pushed.
6. Commit the changelog before or with the release tag.

## Releases

| Release | Date | Repository | Description |
|---------|------|------------|-------------|
| [v0.5.0](v0.5.0.md) | 2026-12-20 | vulkan-engine | [description](v0.5.0-description.md) |
| [v0.4.1](v0.4.1.md) | 2026-12-15 | vulkan-engine | [description](v0.4.1-description.md) |
| [v0.4.0](v0.4.0.md) | 2026-12-07 | vulkan-engine | [description](v0.4.0-description.md) |
| [v0.3.6](v0.3.6.md) | 2026-12-03 | vulkan-engine | [description](v0.3.6-description.md) |
| [v0.3.5](v0.3.5.md) | 2026-11-22 | vulkan-engine | [description](v0.3.5-description.md) |
| [v0.3.4](v0.3.4.md) | 2026-11-10 | vulkan-engine | [description](v0.3.4-description.md) |
| [v0.3.3](v0.3.3.md) | 2026-10-24 | vulkan-engine | [description](v0.3.3-description.md) |
| [v0.3.2](v0.3.2.md) | 2026-10-04 | vulkan-engine | [description](v0.3.2-description.md) |
| [v0.3.1](v0.3.1.md) | 2026-10-03 | vulkan-engine | [description](v0.3.1-description.md) |
| [v0.3.0](v0.3.0.md) | 2026-09-18 | vulkan-engine | [description](v0.3.0-description.md) |
| [v0.2.6](v0.2.6.md) | 2026-07-29 | vulkan-engine | [description](v0.2.6-description.md) |
| [v0.2.5](v0.2.5.md) | 2026-07-28 | vulkan-engine | [description](v0.2.5-description.md) |
| [v0.2.4](v0.2.4.md) | 2026-07-22 | vulkan-engine | [description](v0.2.4-description.md) |
| [v0.2.3](v0.2.3.md) | 2026-07-07 | vulkan-engine | [description](v0.2.3-description.md) |
| [v0.2.2](v0.2.2.md) | 2026-06-26 | vulkan-engine | [description](v0.2.2-description.md) |
| [v0.2.1](v0.2.1.md) | 2026-05-06 | vulkan-engine | [description](v0.2.1-description.md) |
| [v0.2.0](v0.2.0.md) | 2026-05-05 | vulkan-engine | [description](v0.2.0-description.md) |
| [v0.1.9](v0.1.9.md) | 2025-12-06 | lithos-engine | [description](v0.1.9-description.md) |
| [v0.1.8](v0.1.8.md) | 2025-09-21 | lithos-engine | [description](v0.1.8-description.md) |
| [v0.1.7](v0.1.7.md) | 2025-09-17 | lithos-engine | [description](v0.1.7-description.md) |
| [v0.1.6](v0.1.6.md) | 2025-09-11 | lithos-engine | [description](v0.1.6-description.md) |
| [v0.1.5](v0.1.5.md) | 2025-09-11 | lithos-engine | [description](v0.1.5-description.md) |
| [v0.1.4](v0.1.4.md) | 2025-08-25 | lithos-engine | [description](v0.1.4-description.md) |
| [v0.1.3](v0.1.3.md) | 2025-07-15 | lithos-engine | [description](v0.1.3-description.md) |
| [v0.1.2](v0.1.2.md) | 2025-07-11 | lithos-engine | [description](v0.1.2-description.md) |
| [v0.1.1](v0.1.1.md) | 2025-06-27 | lithos-engine | [description](v0.1.1-description.md) |
| [v0.1.0](v0.1.0.md) | 2025-03-14 | lithos-engine | [description](v0.1.0-description.md) |
| [v0.0.9](v0.0.9.md) | 2025-03-13 | lithos-engine | [description](v0.0.9-description.md) |
| [v0.0.8](v0.0.8.md) | 2025-03-09 | lithos-engine | [description](v0.0.8-description.md) |
| [v0.0.7](v0.0.7.md) | 2025-03-06 | lithos-engine | [description](v0.0.7-description.md) |
| [v0.0.6](v0.0.6.md) | 2025-03-04 | lithos-engine | [description](v0.0.6-description.md) |
| [v0.0.5](v0.0.5.md) | 2025-02-28 | lithos-engine | [description](v0.0.5-description.md) |
| [v0.0.4](v0.0.4.md) | 2025-02-26 | lithos-engine | [description](v0.0.4-description.md) |
| [v0.0.3](v0.0.3.md) | 2025-02-08 | lithos-engine | [description](v0.0.3-description.md) |
| [v0.0.2](v0.0.2.md) | 2025-01-30 | lithos-engine | [description](v0.0.2-description.md) |
| [v0.0.1](v0.0.1.md) | 2025-01-26 | lithos-engine | [description](v0.0.1-description.md) |
