# Release procedure

`library.json` is the version source of truth. Use annotated tags for new releases.
Published tags are immutable, including the historical lightweight `v2.0.0`.
Run every command from the repository root on the intended release commit.
On Windows, invoke PlatformIO only through `scripts\pio.cmd`.

## 1. Prepare the release candidate

Start from a clean working tree on the intended `main` branch. Fetch remotes
and fast-forward to its upstream before editing; stop on dirty, divergent, or
conflicted state instead of overwriting work.

```powershell
git status --short --branch
git diff --check
```

Choose the version under `AGENTS.md` and use
`python scripts/generate_version.py bump patch`, `bump minor`, or `bump major`
as appropriate, or `set X.Y.Z` for an explicit version. If `library.json`
already carries the intended version because it was set during development,
do not bump it again; run `python scripts/generate_version.py check` instead.
Confirm `library.json`, `idf_component.yml`, `Doxyfile`, and
`include/LDC161x/Version.h` all report the new version. Update the current
version prose: the release paragraph and the PlatformIO `lib_deps` tag in
`README.md`, and the Release state section of `docs/VALIDATION_STATUS.md`.
Review the supported-version table in `SECURITY.md` for a major release.
Promote the completed `CHANGELOG.md` entries to a dated version section, add
its `[X.Y.Z]` compare link, and move the `[Unreleased]` compare base to the new
tag. Keep historical version/tag references intact and this procedure
parameterised.

Review the validation boundary; the F1 no-sensor and F2 LDC1612 bench reports
qualify only their own fixtures and firmware commits, not product hardware or
later behavior-changing firmware.

Derive the release variables from the prepared metadata:

```powershell
$version = (Get-Content library.json -Raw | ConvertFrom-Json).version
$tag = "v$version"
```

## 2. Commit and validate the exact candidate

Review exactly what will enter the release, then commit it:

```powershell
git status --short --branch
git diff --stat
git diff
git add -A
git diff --cached --check
git diff --cached --stat
git diff --cached
git commit -m "Prepare release $tag"
if ($LASTEXITCODE -ne 0) { throw "Release commit failed" }
if (git status --porcelain) { throw "Release candidate must be clean" }
$releaseSha = git rev-parse HEAD
```

Run every command in the
[required software checks](VALIDATION_STATUS.md#required-software-checks) list,
which is maintained there as the single copy, from this clean commit. Every
command must succeed and leave the tree clean. If a correction is needed,
commit it, capture the new `$releaseSha`, and repeat validation before pushing.

## 3. Push and wait for CI

```powershell
if ((git rev-parse HEAD) -ne $releaseSha -or (git status --porcelain)) {
    throw "Release candidate changed; repeat validation"
}
git push origin main
if ($LASTEXITCODE -ne 0) { throw "Release push failed" }
```

Check every commit pushed for this release. Investigate each failed run,
push the correction and verify the replacement. Record each failure, its
cause and the fixing commit. Wait for every required job on the exact final
`main` commit to pass before tagging. Inspect the candidate with GitHub CLI.

```powershell
gh run list --commit $releaseSha --limit 5
$releaseRun = gh run list --workflow ci.yml --commit $releaseSha --limit 1 --json databaseId --jq '.[0].databaseId'
if (-not $releaseRun) { throw "CI run for $releaseSha is not visible yet; retry this block" }
gh run watch $releaseRun --exit-status
```

## 4. Create and push the annotated tag

Create the annotated tag locally and push it after checking the release commit.

```powershell
git fetch --prune --tags
if ($LASTEXITCODE -ne 0) { throw "Release fetch failed" }
git status --short --branch
git rev-list --left-right --count HEAD...origin/main
if ((git status --porcelain) -or (git rev-parse HEAD) -ne $releaseSha -or
    (git rev-parse origin/main) -ne $releaseSha) {
    throw "Release candidate changed; repeat validation and CI before tagging"
}
git tag --list $tag
if (git tag --list $tag) { throw "Tag exists. Check publication and tag CI before proceeding." }
$releaseRuns = gh run list --workflow ci.yml --commit $releaseSha --limit 1 --json status,conclusion | ConvertFrom-Json
if ($LASTEXITCODE -ne 0 -or -not $releaseRuns -or
    $releaseRuns[0].status -ne 'completed' -or
    $releaseRuns[0].conclusion -ne 'success') {
    throw "The exact release commit must have successful CI before tagging"
}
git tag -a $tag $releaseSha -m "Release $tag"
if ($LASTEXITCODE -ne 0) { throw "Annotated release tag creation failed" }
git show --stat $tag
git push origin $tag
if ($LASTEXITCODE -ne 0) { throw "Release tag push failed" }
```

The status must be clean, the existing-tag query must print nothing, and the
listed CI run must be complete and successful. The tagged commit must be the
reviewed green `main` commit.

### Verify the tag before publication

Check that the tag push triggered its own CI run for `$tag` at `$releaseSha`
and wait for all required jobs to pass. The current `ci.yml` runs on pushes
to `main` and pull requests targeting `main`. It has no tag trigger. Until
tag CI is available, publication is blocked by the repository release rules.

If the tag run fails, fix the cause on `main`, repeat validation and CI, and
move only the **unpublished** tag to the verified commit. Verify the new
tag run and report the failed run, cause and fixing commit. Never move a
published tag.

## 5. Publish the GitHub release

Write the release notes in a temporary file outside the repository
(`$releaseNotes` below) with:

1. one short paragraph that names the main user-visible changes;
2. a `Hardware evidence and its limits` section taken from
   `docs/VALIDATION_STATUS.md`: what was run on which fixture and firmware
   commit, and what was not run; and
3. the matching `$version` section of `CHANGELOG.md`.

Link repository-only files such as `docs/reports/README.md` through the tag
(`https://github.com/janhavelka/LDC161x/blob/$tag/...`) so the links keep
pointing at the released text. Then publish the release on the existing tag:

```powershell
$releaseNotes = Join-Path $env:TEMP "LDC161x-$tag-release-notes.md"
gh release create $tag --verify-tag --title "LDC161x $tag" --notes-file $releaseNotes
```

In the GitHub UI, choose the pushed tag instead of creating a new one, keep
`main` as the target, and use the same title and notes.

Verify the published objects:

```powershell
git ls-remote --tags origin "refs/tags/$tag" "refs/tags/$tag^{}"
gh release view $tag
```
