# Agent notes

## Porting a PC mod option

To add, port or fix a PC mod feature (for example an NFSU2 Extra Options setting), follow
[.claude/skills/modding/SKILL.md](.claude/skills/modding/SKILL.md). In short:

- Identify the mod's ini, the mod's version and the options in scope.
- Make a table of every change the mod makes for those options, from its source and checked against its release.
- Map the changes onto the port. Writes into guest `.text` do nothing, so:
  - data patches go in `modrt::applyPatches`;
  - operand edits go in `MOD_SWITCHES`;
  - other code changes go in a native override.
- Check for conflicts with the cfg, the port's natives and other mods. If there are any, ask the user.
- Replicate the mod exactly, switched only by its ini key and editable in the Mods tab.
- A mod is one folder in `src/mods` and one line in `src/mods/list.def`: [docs/adding-a-mod.md](docs/adding-a-mod.md).
- Tag every change `// {Mod} {version} [{Section}] {Key}`.

## Host tests

`tests/run_host_tests.sh [scratch folder]` runs every part in `tests/host.d` in parallel (cores minus 2; `-j N` to
change), each in its own folder with a log, and prints each part's check line and a summary. It exits non-zero if any
part fails. Run the full suite before a merge.

While working, run less:

- `--only bayview mods_edit` runs those parts (`--list` names them).
- `--changed [base]` runs the parts that use files changed since `base` (default `development`), from what an earlier
  run in the same scratch folder recorded. Without a record, or for a new source file, it runs everything.

`--clean` deletes each passing part's folder (the log stays) when disk space is short.

Each source is compiled once per flag set and run, through ccache when it is installed. Parts get their own `$out` and
`TMPDIR`, so a new part must keep its files under `$out`.
