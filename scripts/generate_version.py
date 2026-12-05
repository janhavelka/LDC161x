#!/usr/bin/env python3
"""Synchronize Version.h from library.json and expose build metadata via macros.

Default behavior:
- as a PlatformIO ``pre:`` extra script: sync generated headers if needed
- as a PlatformIO ``post:`` extra script: add the build metadata defines (date,
  time, git commit and status) to the project-source environment only. The
  framework and libraries keep identical flags, so PlatformIO reuses their
  objects instead of recompiling them for every new timestamp. List the script
  in both phases:
      extra_scripts = pre:scripts/generate_version.py, post:scripts/generate_version.py
  Without the ``post:`` entry, the ``pre:`` run falls back to the global
  environment, which works but recompiles the framework on every build.
- when run standalone: sync generated headers if needed

Standalone commands:
  sync
      Synchronize generated headers and package/documentation version metadata.
  check
      Exit with code 1 when synchronized outputs are out of date.
  bump patch|minor|major
      Update library.json, then regenerate generated headers.
  set X.Y.Z
      Set an explicit semantic version, then regenerate generated headers.

Reproducible build metadata:
  SOURCE_DATE_EPOCH=<unix-seconds>
      Use a deterministic UTC timestamp for injected build metadata.
  LDC161X_REPRODUCIBLE_BUILD=1
      Use 1970-01-01 00:00:00 UTC when SOURCE_DATE_EPOCH is not set.
"""

from __future__ import annotations

import json
import os
import re
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path
from typing import Dict, List, Tuple

ENV = None
PROJENV = None
try:
    Import("env")  # type: ignore[name-defined]  # PlatformIO / SCons built-in
    ENV = env  # type: ignore[name-defined]
except Exception:
    ENV = None

if ENV is not None:
    try:
        # PlatformIO exports projenv once the project builder exists, so only
        # post: scripts see it. SCons raises UserError before that.
        Import("projenv")  # type: ignore[name-defined]
        PROJENV = projenv  # type: ignore[name-defined]
    except Exception:  # pylint: disable=broad-except
        PROJENV = None

SEMVER_RE = re.compile(r"^(\d+)\.(\d+)\.(\d+)$")
def _find_project_root() -> Path:
    if ENV is not None:
        return Path(ENV["PROJECT_DIR"]).resolve()
    return Path(__file__).resolve().parent.parent


def _read_text(path: Path) -> str:
    with open(path, "r", encoding="utf-8") as handle:
        return handle.read()


def _write_text(path: Path, content: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(content)


def _load_library_json(path: Path) -> Dict[str, object]:
    with open(path, "r", encoding="utf-8") as handle:
        return json.load(handle)


def _write_library_json(path: Path, data: Dict[str, object]) -> None:
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        json.dump(data, handle, indent=2)
        handle.write("\n")


def _parse_semver(version: str) -> Tuple[int, int, int]:
    match = SEMVER_RE.match(version)
    if not match:
        raise ValueError(f"Invalid semantic version: {version}")
    return tuple(int(part) for part in match.groups())


def _bump_semver(version: str, part: str) -> str:
    major, minor, patch = _parse_semver(version)
    if part == "major":
        return f"{major + 1}.0.0"
    if part == "minor":
        return f"{major}.{minor + 1}.0"
    if part == "patch":
        return f"{major}.{minor}.{patch + 1}"
    raise ValueError(f"Unknown bump target: {part}")


def _resolve_namespace_dir(project_root: Path) -> Path:
    include_root = project_root / "include"
    if not include_root.exists():
        raise FileNotFoundError(f"Missing include directory: {include_root}")

    candidates = [path for path in include_root.iterdir() if path.is_dir()]
    version_candidates = [path for path in candidates if (path / "Version.h").exists()]

    if len(version_candidates) == 1:
        return version_candidates[0]
    if len(candidates) == 1:
        return candidates[0]
    if len(version_candidates) > 1:
        raise RuntimeError(
            f"Multiple Version.h candidates under {include_root}: "
            + ", ".join(str(path) for path in version_candidates)
        )
    raise RuntimeError(
        f"Unable to resolve namespace directory under {include_root}; found: "
        + ", ".join(path.name for path in candidates)
    )


def _macro_prefix(namespace: str) -> str:
    return "".join(ch if ch.isalnum() else "_" for ch in namespace).upper()


def _get_git_info(project_root: Path) -> Tuple[str, str]:
    try:
        commit_result = subprocess.run(
            ["git", "rev-parse", "--short", "HEAD"],
            cwd=project_root,
            capture_output=True,
            text=True,
            timeout=2,
            check=False,
        )
        commit = commit_result.stdout.strip() if commit_result.returncode == 0 else "unknown"

        status_result = subprocess.run(
            ["git", "status", "--porcelain", "--untracked-files=all"],
            cwd=project_root,
            capture_output=True,
            text=True,
            timeout=2,
            check=False,
        )
        if status_result.returncode != 0:
            git_status = "unknown"
        else:
            git_status = "dirty" if status_result.stdout.strip() else "clean"
        return commit or "unknown", git_status
    except Exception:
        return "unknown", "unknown"


def _cpp_string_literal(value: str) -> str:
    escaped = value.replace("\\", "\\\\").replace('"', '\\"')
    return f'\\"{escaped}\\"'


def _truthy_env(name: str) -> bool:
    return os.environ.get(name, "").strip().lower() in ("1", "true", "yes", "on")


def _build_metadata_datetime() -> datetime:
    source_date_epoch = os.environ.get("SOURCE_DATE_EPOCH", "").strip()
    if source_date_epoch:
        try:
            return datetime.fromtimestamp(int(source_date_epoch), tz=timezone.utc)
        except ValueError as exc:
            raise ValueError("SOURCE_DATE_EPOCH must be an integer Unix timestamp") from exc

    if _truthy_env("LDC161X_REPRODUCIBLE_BUILD"):
        return datetime(1970, 1, 1, 0, 0, 0, tzinfo=timezone.utc)

    return datetime.now()


def _post_phase_configured() -> bool:
    if ENV is None:
        return False
    scripts = ENV.GetProjectOption("extra_scripts", [])
    if isinstance(scripts, str):
        scripts = [scripts]
    for entry in scripts:
        entry = str(entry).strip().replace("\\", "/")
        if entry.startswith("post:") and entry.endswith("/generate_version.py"):
            return True
    return False


def _append_build_metadata_defines(target_env, namespace: str, project_root: Path) -> None:
    now = _build_metadata_datetime()
    build_date = now.strftime("%Y-%m-%d")
    build_time = now.strftime("%H:%M:%S")
    build_timestamp = f"{build_date} {build_time}"
    git_commit, git_status = _get_git_info(project_root)
    prefix = _macro_prefix(namespace)

    target_env.Append(
        CPPDEFINES=[
            (f"{prefix}_BUILD_DATE", _cpp_string_literal(build_date)),
            (f"{prefix}_BUILD_TIME", _cpp_string_literal(build_time)),
            (f"{prefix}_BUILD_TIMESTAMP", _cpp_string_literal(build_timestamp)),
            (f"{prefix}_GIT_COMMIT", _cpp_string_literal(git_commit)),
            (f"{prefix}_GIT_STATUS", _cpp_string_literal(git_status)),
        ]
    )


def _render_version_header(namespace: str, version: str) -> str:
    major, minor, patch = _parse_semver(version)
    version_code = major * 10000 + minor * 100 + patch
    prefix = _macro_prefix(namespace)

    return f'''/**
 * @file Version.h
 * @brief Version information for {namespace}.
 *
 * This file is AUTO-GENERATED by scripts/generate_version.py from library.json.
 * DO NOT EDIT MANUALLY. Update version metadata via library.json or
 * scripts/generate_version.py bump/set commands.
 */

#pragma once

#include <stdint.h>

#ifndef {prefix}_VERSION_STRING
/// @brief Semantic version string override used by generated metadata.
#define {prefix}_VERSION_STRING "{version}"
#endif

#ifndef {prefix}_BUILD_DATE
/// @brief Build date override in YYYY-MM-DD form.
#define {prefix}_BUILD_DATE "unknown-date"
#endif

#ifndef {prefix}_BUILD_TIME
/// @brief Build time override in HH:MM:SS form.
#define {prefix}_BUILD_TIME "unknown-time"
#endif

#ifndef {prefix}_BUILD_TIMESTAMP
/// @brief Combined build date/time override.
#define {prefix}_BUILD_TIMESTAMP {prefix}_BUILD_DATE " " {prefix}_BUILD_TIME
#endif

#ifndef {prefix}_GIT_COMMIT
/// @brief Source Git revision override, or `unknown`.
#define {prefix}_GIT_COMMIT "unknown"
#endif

#ifndef {prefix}_GIT_STATUS
/// @brief Source-tree status override: clean, dirty, or unknown.
#define {prefix}_GIT_STATUS "unknown"
#endif

#ifndef {prefix}_VERSION_FULL
/// @brief Full version/build identity string override.
#define {prefix}_VERSION_FULL {prefix}_VERSION_STRING " (" {prefix}_GIT_COMMIT ", " {prefix}_BUILD_TIMESTAMP ", " {prefix}_GIT_STATUS ")"
#endif

namespace {namespace} {{

/// @brief Major version (breaking changes).
static constexpr uint16_t VERSION_MAJOR = {major};

/// @brief Minor version (backward-compatible features).
static constexpr uint16_t VERSION_MINOR = {minor};

/// @brief Patch version (backward-compatible fixes).
static constexpr uint16_t VERSION_PATCH = {patch};

/// @brief Full semantic version string.
static constexpr const char* VERSION = {prefix}_VERSION_STRING;

/// @brief Encoded version for numeric comparison: MAJOR*10000 + MINOR*100 + PATCH.
static constexpr uint32_t VERSION_CODE = {version_code};

/// @brief Backward-compatible alias used by older repositories.
static constexpr int VERSION_INT = {version_code};

/// @brief Build date string.
static constexpr const char* BUILD_DATE = {prefix}_BUILD_DATE;

/// @brief Build time string.
static constexpr const char* BUILD_TIME = {prefix}_BUILD_TIME;

/// @brief Build timestamp string.
static constexpr const char* BUILD_TIMESTAMP = {prefix}_BUILD_TIMESTAMP;

/// @brief Git commit string.
static constexpr const char* GIT_COMMIT = {prefix}_GIT_COMMIT;

/// @brief Git working tree status string.
static constexpr const char* GIT_STATUS = {prefix}_GIT_STATUS;

/// @brief Full version string with build metadata.
static constexpr const char* VERSION_FULL = {prefix}_VERSION_FULL;

}}  // namespace {namespace}
'''


def _expected_outputs(project_root: Path) -> Dict[Path, str]:
    library_json = project_root / "library.json"
    library_data = _load_library_json(library_json)
    version = str(library_data.get("version", "0.0.0"))
    namespace_dir = _resolve_namespace_dir(project_root)
    namespace = namespace_dir.name

    outputs = {
        namespace_dir / "Version.h": _render_version_header(namespace, version),
    }

    metadata_targets = (
        (
            project_root / "idf_component.yml",
            r"^(?P<prefix>version:\s*)(?P<value>[^\r\n]+)$",
            "ESP-IDF component version",
        ),
        (
            project_root / "Doxyfile",
            r"^(?P<prefix>PROJECT_NUMBER\s*=\s*)(?P<value>[^\r\n]+)$",
            "Doxygen project version",
        ),
    )
    for path, pattern, label in metadata_targets:
        text = _read_text(path)
        matches = list(re.finditer(pattern, text, flags=re.MULTILINE))
        if len(matches) != 1:
            raise RuntimeError(
                f"Expected exactly one {label} field in {path}; found {len(matches)}"
            )
        match = matches[0]
        replacement = f'"{version}"'
        outputs[path] = text[:match.start("value")] + replacement + text[match.end("value"):]

    return outputs


def _sync_outputs(project_root: Path, check_only: bool, quiet: bool) -> bool:
    outputs = _expected_outputs(project_root)
    clean = True

    for path, expected in outputs.items():
        current = _read_text(path) if path.exists() else None
        if current == expected:
            if not quiet:
                print(f"Up to date: {path}")
            continue

        clean = False
        if check_only:
            print(f"Out of date: {path}")
            continue

        _write_text(path, expected)
        print(f"Updated: {path}")

    return clean


def _set_version(project_root: Path, new_version: str) -> str:
    _parse_semver(new_version)
    library_json = project_root / "library.json"
    data = _load_library_json(library_json)
    data["version"] = new_version
    _write_library_json(library_json, data)
    return new_version


def _usage() -> str:
    return (
        "Usage:\n"
        "  scripts/generate_version.py sync\n"
        "  scripts/generate_version.py check\n"
        "  scripts/generate_version.py bump patch|minor|major\n"
        "  scripts/generate_version.py set X.Y.Z\n\n"
        "Environment:\n"
        "  SOURCE_DATE_EPOCH=<unix-seconds>       deterministic UTC build metadata\n"
        "  LDC161X_REPRODUCIBLE_BUILD=1          use 1970-01-01 when SOURCE_DATE_EPOCH is absent"
    )


def main(args: List[str]) -> int:
    project_root = _find_project_root()
    namespace = _resolve_namespace_dir(project_root).name

    if not args:
        _sync_outputs(project_root, check_only=False, quiet=True)
        # Capture identity after synchronization so a stale generated header
        # makes this build visibly dirty instead of masquerading as HEAD. The
        # post: run captures it after this pre: run; without a post: entry,
        # fall back to the global environment here.
        if ENV is not None and not _post_phase_configured():
            print(
                "generate_version.py: no post: entry in extra_scripts; build "
                "metadata goes to the global environment and forces framework "
                "rebuilds",
                file=sys.stderr,
            )
            _append_build_metadata_defines(ENV, namespace, project_root)
        return 0

    command = args[0]
    if command == "sync":
        _sync_outputs(project_root, check_only=False, quiet=False)
        return 0
    if command == "check":
        return 0 if _sync_outputs(project_root, check_only=True, quiet=False) else 1
    if command == "bump":
        if len(args) != 2:
            print(_usage(), file=sys.stderr)
            return 2
        current_version = str(_load_library_json(project_root / "library.json").get("version", "0.0.0"))
        new_version = _bump_semver(current_version, args[1])
        _set_version(project_root, new_version)
        _sync_outputs(project_root, check_only=False, quiet=False)
        print(f"Version bumped: {current_version} -> {new_version}")
        return 0
    if command == "set":
        if len(args) != 2:
            print(_usage(), file=sys.stderr)
            return 2
        new_version = _set_version(project_root, args[1])
        _sync_outputs(project_root, check_only=False, quiet=False)
        print(f"Version set: {new_version}")
        return 0

    print(_usage(), file=sys.stderr)
    return 2


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))

if PROJENV is not None:
    _root = _find_project_root()
    _append_build_metadata_defines(PROJENV, _resolve_namespace_dir(_root).name, _root)
else:
    result = main([])
    if result != 0:
        raise SystemExit(result)
