#!/usr/bin/env python3
"""Host-only tests for the CLI contract and conservative HIL evidence runner."""

from __future__ import annotations

import contextlib
import hashlib
import io
import json
import sys
import tempfile
import time
import types
import unittest
from unittest.mock import patch
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ldc161x_cli_contract as contract
import check_cli_contract as cli_checker
import ldc161x_hil_runner as runner


def sync_output(command: str, body: str = "") -> str:
    return (
        body
        + f"CLI result: command={command} outcome=SUCCESS code=0 detail=0 msg=OK\n> "
    )


def async_output(command: str, session: int, body: str = "") -> str:
    return (
        f"CLI scheduled: command={command} session={session}\n"
        + body
        + f"CLI result: command={command} session={session} "
        "outcome=SUCCESS code=0\n> "
    )


def version_output(commit: str = "abcdef1") -> str:
    return (
        f"version=3.0.0 firmware_git={commit} firmware_status=clean "
        "build_timestamp=2026-08-30T12:34:56 platform=pioarduino-55.03.311 "
        "framework=arduino framework_version=3.3.11 idf_version=v5.5.5 "
        "target=esp32s2 i2c_backend=esp-idf-new-master frequency_hz=400000\n> "
    )


def cfg_output() -> str:
    blocks = []
    for label in ("desired", "staged"):
        blocks.extend((
            f"Configuration: {label} revision=1 applied=APPLIED_ACTIVE staged_dirty=0",
            f"cfg label={label} address=0x2A variant=LDC1614 variant_channels=4 "
            "selected=0x01 mode=single ref_source=external ref_hz=40000000 "
            "tolerance_ppm=100 deglitch=10 activation=full timeout_ms=10 "
            "rp_override=0 auto_amplitude=0 high_current=0 intb_config=1 "
            "error_reporting=0xF8FD revision=1 applied=APPLIED_ACTIVE",
            "  binding address=0x2A variant=LDC1614 physical_mask=0x0F "
            "write_callback=1 read_callback=1",
            "  conversion selected_mask=0x01 mode=single active_channel=0 rr_sequence=0",
            "  reference_clock source=EXTERNAL frequency_hz=40000000 tolerance_ppm=100",
            "  options timeout_ms=10 deglitch=10 activation=FULL rp_override=0 "
            "auto_amplitude=0 high_current=0 intb_enabled=1 intb_callback=1",
        ))
        for channel in range(4):
            blocks.append(
                f"  channel={channel} selected={1 if channel == 0 else 0} "
                "rcount=1238 settle_count=10 fin_divider=2 fref_divider=2 "
                "offset=0 drive_code=10 drive_ua=60 sensor_min_hz=100000 "
                "sensor_max_hz=5000000"
            )
        blocks.append(
            "  error_config=0xF8FD data_under=1 data_over=1 data_watchdog=1 "
            "data_amplitude_high=1 data_amplitude_low=1 status_under=1 "
            "status_over=1 status_watchdog=1 status_amplitude_high=1 "
            "status_amplitude_low=1 status_zero_count=1 data_ready=1"
        )
    return "\n".join((*blocks, "> "))


def probe_output(session: int = 9) -> str:
    return async_output(
        "probe", session,
        "manufacturer_id=0x5449 device_id=0x3055 match=YES code=0\n",
    )


def samplerate_output(count: int = 2, channel: int = 0) -> str:
    status_raw = 0x0040 | (8 >> channel)
    samples = "".join(
        f"samplerate_ready sample={index} check=1 ready=1 status_snapshot=1 "
        f"status_raw=0x{status_raw:04X} code=0 deadline_ms=10000\n"
        f"samplerate_sample={index} selected=1 valid=1 fresh=1 error=0 newer_pending=0 "
        "within_bounds=1 frequency_hz=1000000.000000 code=0\n"
        for index in range(count)
    )
    return async_output("samplerate", 21, samples +
                        f"SampleRate result: requested={count} ok={count} fail=0 "
                        f"elapsed_ms={count * 10} hz=100.000000 ready_checks={count} "
                        f"ready_status_raw=0x{status_raw:04X}\n")


def status_output() -> str:
    return (
        "STATUS=0x2048 observed=1 raw=0x2048 drdy=1 unread=0x01 "
        "err_ch=0 ur=1 or=0 wd=0 ah=0 al=0 zc=0\n"
        "  Status: OK (code=0, detail=0)\n  Message: OK\n> "
    )


def drv_output() -> str:
    return (
        "state bound=1 applied=APPLIED_ACTIVE profile_dirty=0 session_kind=NONE "
        "active=0 pending_result=0\n"
        "drv bound=1 applied=APPLIED_ACTIVE revision=1 active=0 "
        "result_available=0 attempts=10 success=10 failures=0 last_code=0\n"
        "transport attempts=10 success=10 failures=0\n"
        "config_fault valid=0 job=NONE phase=NONE register=0xFF channel=255 "
        "effects=0x00 effects_names=NONE\n> "
    )


def recovery_state_output() -> str:
    return (
        "state bound=1 applied=UNKNOWN profile_dirty=0 session_kind=NONE "
        "active=0 pending_result=0\n> "
    )


def help_output() -> str:
    labels = runner.HELP_SECTION_LABELS
    lines = ["=== LDC161x CLI ==="]
    current = None
    for spec in contract.COMMAND_SPECS:
        if spec.section != current:
            current = spec.section
            lines.extend(("", f"[{labels[current]}]"))
        for synopsis in spec.synopses:
            lines.append(f"  {synopsis:<56} - description")
    lines.extend(("", "Settings edit a staged profile with zero I2C.",
                  "DATA/STATUS raw reads are destructive.",
                  f"command_count={len(contract.COMMAND_SPECS)}", "> "))
    return "\n".join(lines)


def dump_output(scope: str, count: int, session: int) -> str:
    record_scope = "dump_all" if scope == "all" else "dump_config"
    addresses = sorted(
        runner.LDC1614_ALL_REGISTERS
        if scope == "all" else runner.LDC1614_CONFIG_REGISTERS
    )
    assert len(addresses) == count
    records = ""
    for address in addresses:
        name, access, destructive = runner.expected_register_descriptor(address)
        records += (
            f"{record_scope} register=0x{address:02X} name={name} access={access} "
            f"destructive={destructive} value=0x0000 reserved_valid=1\n"
        )
    return async_output(
        "dump", session,
        records + f"dump complete scope={scope} count={count} failures=0\n",
    )


def base_golden_outputs() -> dict[str, str]:
    status_clean = (
        "STATUS=0x0040 observed=1 raw=0x0040 drdy=1 unread=0x00 err_ch=255 "
        "ur=0 or=0 wd=0 ah=0 al=0 zc=0\n"
        "  Status: OK (code=0, detail=0)\n> "
    )
    batch = (
        "batch type=SEQUENTIAL_READOUT selected=0x01 valid=0x01 fresh=0x01 "
        "error=0x00 newer_pending=0x00 revision=1 completed_ms=100 simultaneous=0\n"
        "status_before=0x0048 observed=1 raw=0x0048 drdy=1 unread=0x01 "
        "err_ch=255 ur=0 or=0 wd=0 ah=0 al=0 zc=0\n"
        "status_after=0x0000 observed=1 raw=0x0000 drdy=0 unread=0x00 "
        "err_ch=255 ur=0 or=0 wd=0 ah=0 al=0 zc=0\n"
        "sample channel=0 msb=0x0001 lsb=0x0002 raw=0x0010002 raw28=0x0010002 "
        "quality=0x0001 quality_names=FRESH frequency_hz=1000.0 bounds=PASS\n"
    )
    generic = lambda command: f"CLI result: command={command} outcome=SUCCESS code=0\n> "
    outputs = {
        "help": help_output(),
        "color off": "color enabled=0\n> ",
        "color on": "color enabled=1\n> ",
        "verbose 1": "verbose enabled=1\n> ",
        "verbose 0": "verbose enabled=0\n> ",
        "version": version_output(),
        "bus": (
            "bus open=1 backend=esp-idf-new-master port=0 sda=8 scl=9 "
            "sda_level=1 scl_level=1 address=0x2A frequency_hz=400000 "
            "timeout_ms=10\n> "
        ),
        "busfreq": (
            "busfreq previous_hz=400000 requested_hz=400000 active_hz=400000 "
            "reinitialized=0 outcome=SUCCESS code=0\n> "
        ),
        "diag": (
            "diag platform=pioarduino-55.03.311 framework=arduino "
            "framework_version=3.3.11 idf_version=v5.5.5 target=esp32s2 "
            "frequency_hz=400000 bound=1 applied=APPLIED_ACTIVE revision=1 "
            "profile_dirty=0 active=0 pending_result=0 attempts=10 success=10 "
            "failures=0 last_code=0 outcome=SUCCESS code=0\n> "
        ),
        "xfer stats": (
            "xfer write=5 write_read=5 discover=0 total=10 failures=0 "
            "last_code=0 outcome=SUCCESS code=0\n> "
        ),
        "discover": async_output(
            "discover", 1,
            "discover address=0x2A strap=ADDR_GND manufacturer_id=0x5449 "
            "device_id=0x3055 match=1 variant=UNKNOWN code=0 detail=0\n"
            "discover address=0x2B strap=ADDR_VDD manufacturer_id=unavailable "
            "device_id=unavailable match=0 variant=UNKNOWN code=14 detail=259\n"
            "discover tested=2 responding=1 matched=1 mismatched=0 failed=1 "
            "variant=UNKNOWN code=0\n",
        ),
        "init": async_output("init", 0),
        "apply": async_output("apply", 0),
        "resetreapply confirm": async_output("resetreapply", 0),
        "probe": probe_output(2),
        "reg 0x7E": (
            "reg register=0x7E name=MANUFACTURER_ID access=R destructive=0 "
            "value=0x5449 reserved_valid=1\n"
            "register_decode name=MANUFACTURER_ID expected=0x5449 match=1 "
            "variant=UNKNOWN\n"
            "  Status: \x1b[32mOK\x1b[0m (code=0, detail=0)\n"
            "  Message: OK\n> "
        ),
        "reg 0x7F": (
            "reg register=0x7F name=DEVICE_ID access=R destructive=0 "
            "value=0x3055 reserved_valid=1\n"
            "register_decode name=DEVICE_ID expected=0x3055 match=1 "
            "variant=UNKNOWN\n"
            "  Status: \x1b[32mOK\x1b[0m (code=0, detail=0)\n"
            "  Message: OK\n> "
        ),
        "status": status_clean,
        "status_raw": "status_raw=0x0040 code=0\n> ",
        "ready": (
            "ready=1 code=0\nready_status=0x0040 observed=1 raw=0x0040 "
            "drdy=1 unread=0x00 err_ch=255 ur=0 or=0 wd=0 ah=0 al=0 zc=0\n> "
        ),
        "cfg": cfg_output(),
        "job": (
            "job active=0 operation=0 kind=NONE phase=NONE transfers=0 maximum=0 "
            "requested=0x00 completed=0x00 deadline_ms=0 effects=0x00 "
            "effects_names=NONE revision=1\n"
            "session active=0 id=0 kind=NONE phase=NONE phase_code=0 "
            "completed=0/0 pass=0 fail=0 skip=0\n> "
        ),
        "result": (
            "Operation result: operation=7 kind=RESET_AND_REAPPLY outcome=SUCCESS effects=0x02 "
            "effects_names=PARTIAL_WRITE revision=1 completed_ms=99 "
            "phase=WRITE_MUX_CONFIG reg=0x1B channel=255 transfers=26 maximum=26 "
            "code=0 detail=0 msg=OK\n> "
        ),
        "state": (
            recovery_state_output()
        ),
        "profile show": "Configuration: staged revision=1\ncfg label=staged address=0x2A\n> ",
        "profile validate": (
            "profile field=all channel=all dirty=0 valid=1 outcome=VALID code=0 "
            "i2c_attempts=0\n> "
        ),
        "profile discard": (
            "CLI preview: field=profile dirty=0 valid=unknown channel=none "
            "outcome=DISCARDED code=0 i2c_attempts=0\n> "
        ),
        "dump config": dump_output("config", 23, 3),
        "dump all confirm": dump_output("all", 35, 4),
        "verify": async_output(
            "verify", 5,
            "verify complete checked=23 matched=23 mismatched=0 read_failures=0\n",
        ),
        "wake": async_output("wake", 0),
        "selftest": async_output(
            "selftest", 6,
            "selftest identity=completed config=completed status=completed helpers=completed\n"
            "Selftest result: pass=8 fail=0 skip=1\n",
        ),
        "read 0x01": async_output("read", 0, batch),
        "sleep": generic("sleep"),
        "decode status 0x0040": (
            "decode kind=status decoded_status=0x0040 observed=1 raw=0x0040 "
            "drdy=1 unread=0x00 err_ch=255 ur=0 or=0 wd=0 ah=0 al=0 zc=0\n> "
        ),
        "decode data 0x0000 0x0000": (
            "decode kind=data raw=0x0000 msb=0x0000 lsb=0x0000 count=0x0000000 "
            "quality=0x0002 quality_names=STALE\n> "
        ),
        "freq desired 0 0x0100000": (
            "profile=desired channel=0 raw=0x0100000 "
            "frequency_hz=156250.000000 code=0\n> "
        ),
        "freq staged 0 0x0100000": (
            "profile=staged channel=0 raw=0x0100000 "
            "frequency_hz=156250.000000 code=0\n> "
        ),
        "timing desired 0x01": (
            "profile=desired mask=0x01 wake_settle_us=1000 conversion_us=1000 "
            "sequential_frame_us=2000 acquisition_transfers=4 code=0\n> "
        ),
        "timing staged 0x01": (
            "profile=staged mask=0x01 wake_settle_us=1000 conversion_us=1000 "
            "sequential_frame_us=2000 acquisition_transfers=4 code=0\n> "
        ),
        "driveua 0": "code=0 microamps=16\n> ",
        "wreg 0x1A 0x3481 confirm": (
            "wreg register=0x1A name=CONFIG access=RW "
            "value=0x3481 code=0\n"
            "  Status: \x1b[32mOK\x1b[0m (code=0, detail=0)\n"
            "  Message: OK\n> "
        ),
        "invalidate confirm": generic("invalidate"),
        "busrecover confirm": generic("busrecover"),
        "end": generic("end"),
        "bind": "CLI result: command=bind outcome=SUCCESS code=0 detail=0 msg=OK\n> ",
        "cancel": "CLI result: command=cancel outcome=SUCCESS code=0 session=0\n> ",
        "drv": drv_output(),
    }
    return outputs


def config_golden_output(command: str) -> str:
    tokens = command.split()
    name = tokens[0]
    if command == "profile reset":
        return ("CLI preview: field=profile dirty=1 valid=unknown channel=none "
                "outcome=RESET code=0 i2c_attempts=0\n> ")
    if command == "profile validate":
        return ("profile field=all channel=all dirty=1 valid=1 outcome=VALID "
                "code=0 i2c_attempts=0\n> ")
    if command == "profile discard":
        return ("CLI preview: field=profile dirty=0 valid=unknown channel=none "
                "outcome=DISCARDED code=0 i2c_attempts=0\n> ")
    if command == "drv":
        return drv_output()
    if name == "mode":
        primary = (f"mode=single channel={tokens[2]} count=1" if tokens[1] == "single"
                   else f"mode=seq channel=none count={tokens[2]}")
        field = "mode"
    elif name == "refclk":
        primary = f"source={tokens[1]} hz={tokens[2]} ppm={tokens[3]}"
        field = "refclk"
    elif name == "deglitch":
        primary, field = f"mhz={tokens[1]}", "deglitch"
    elif name == "activation":
        primary, field = f"mode={tokens[1]}", "activation"
    elif name == "timeout":
        primary, field = f"timeout_ms={tokens[1]}", "timeout"
    elif name in ("rp", "autoamp", "highcurrent", "intbconfig"):
        primary, field = f"enabled={tokens[1]}", name
    elif name == "errors":
        enabled = "0" if tokens[1] == "none" else "1"
        primary = "errors " + " ".join(
            f"{field_name}={enabled}" for field_name in
            (
                "data_under", "data_over", "data_watchdog",
                "data_amplitude_high", "data_amplitude_low", "status_under",
                "status_over", "status_watchdog", "status_amplitude_high",
                "status_amplitude_low", "status_zero_count", "data_ready",
            )
        ) + (" encoded=0x0000" if enabled == "0" else " encoded=0xF8FD")
        if tokens[1] == "show":
            return primary + "\n> "
        field = "errors"
    elif name == "error":
        primary, field = f"field={tokens[1]} enabled={tokens[2]}", tokens[1]
    elif name in ("rcount", "settle", "findiv", "frefdiv", "offset"):
        primary, field = f"channel={tokens[1]} value={tokens[2]}", name
    else:
        raise AssertionError(f"no config golden for {command}")
    return (
        primary + "\n" +
        f"CLI preview: field={field} dirty=1 valid=unknown channel=none "
        "outcome=STAGED code=0 i2c_attempts=0\n> "
    )


def cpp_contract_source() -> str:
    sections = {
        "Common": "COMMON",
        "Lifecycle": "LIFECYCLE",
        "Measurements": "MEASUREMENTS",
        "Configuration": "CONFIGURATION",
        "Registers and helpers": "REGISTERS_AND_HELPERS",
        "Diagnostics": "DIAGNOSTICS",
    }
    rows = []
    for spec in contract.COMMAND_SPECS:
        aliases = " ".join(spec.aliases)
        synopses = "\\n".join(spec.synopses)
        evidence = " ".join(spec.output_keys)
        rows.append(
            "  {CommandId::%s, \"%s\", \"%s\", \"%s\", \"description\", "
            "HelpSection::%s, CommandSafety::%s, ExecutionKind::%s, "
            "FixtureRequirement::%s, \"%s\"},"
            % (
                spec.command_id, spec.canonical, aliases, synopses,
                sections[spec.section], spec.safety, spec.execution,
                spec.fixture, evidence,
            )
        )
    return "static constexpr CommandSpec COMMAND_SPECS[] = {\n" + "\n".join(rows) + "\n};\n"


class CliManifestTests(unittest.TestCase):
    def test_manifest_is_complete_ordered_and_bounded(self) -> None:
        self.assertEqual((), contract.validate_contract())
        self.assertEqual(71, len(contract.COMMAND_SPECS))
        self.assertEqual("help", contract.COMMAND_SPECS[0].canonical)
        self.assertEqual("sd", contract.COMMAND_SPECS[-1].canonical)
        self.assertTrue(
            all(len(line) <= contract.HELP_SYNOPSIS_WIDTH
                for spec in contract.COMMAND_SPECS for line in spec.synopses)
        )

    def test_aliases_and_stale_tokens_are_explicit(self) -> None:
        expected = {
            "?": "help", "ver": "version", "acquire": "read",
            "progress": "job", "drdy": "ready", "settings": "cfg",
            "rreg": "reg", "health": "drv", "i2c": "bus",
            "i2cfreq": "busfreq", "scan": "discover", "stop": "cancel", "id": "probe",
        }
        self.assertEqual(
            expected,
            {alias: spec.canonical for spec in contract.COMMAND_SPECS for alias in spec.aliases},
        )
        self.assertEqual(("begin", "sync", "readall", "initidrive"), contract.STALE_COMMANDS)

    def test_cpp_table_parser_compares_all_metadata(self) -> None:
        source = cpp_contract_source()
        self.assertEqual(71, len(contract.parse_cpp_command_specs(source)))
        self.assertEqual((), contract.compare_cpp_command_specs(source, "fixture"))

        drifted = source.replace("CommandId::JOB", "CommandId::PROGRESS", 1)
        errors = contract.compare_cpp_command_specs(drifted, "fixture")
        self.assertTrue(any("command id" in error and "JOB" in error for error in errors))

    def test_hil_groups_cover_both_profiles_without_stale_commands(self) -> None:
        for profile in ("arduino", "idf"):
            sensor = runner.default_commands(profile, "default")
            no_sensor = runner.default_commands(profile, "no-sensor")
            self.assertIn("discover", sensor)
            self.assertIn("job", sensor)
            self.assertIn("selftest", sensor)
            self.assertIn("read 0x01", no_sensor)
            self.assertIn("ready", no_sensor)
            sleep_index = no_sensor.index("sleep")
            wake_after_sleep = no_sensor.index("wake", sleep_index + 1)
            self.assertLess(no_sensor.index("init"), sleep_index)
            self.assertLess(sleep_index, wake_after_sleep)
            self.assertEqual("drv", no_sensor[-1])
            for stale in contract.STALE_COMMANDS:
                self.assertFalse(any(runner.command_name(item) == stale for item in no_sensor))

    def test_no_sensor_recovery_fences_are_exact_and_ordered(self) -> None:
        commands = contract.NO_SENSOR_COMMANDS
        self.assertEqual(59, len(commands))
        for sequence in contract.NO_SENSOR_REQUIRED_SUBSEQUENCES:
            width = len(sequence)
            self.assertTrue(any(
                commands[index:index + width] == sequence
                for index in range(len(commands) - width + 1)
            ), sequence)
        for invalidator in (
            "wreg 0x1A 0x3481 confirm", "invalidate confirm", "end",
        ):
            index = commands.index(invalidator)
            expected_next = "bind" if invalidator == "end" else "init"
            self.assertEqual(expected_next, commands[index + 1])
        self.assertEqual(("cancel", "wake", "drv"), commands[-3:])

    def test_sensor_initialization_is_activated_before_readiness_checks(self) -> None:
        commands = contract.SENSOR_COMMANDS
        for sequence in contract.SENSOR_REQUIRED_SUBSEQUENCES:
            width = len(sequence)
            self.assertTrue(any(
                commands[index:index + width] == sequence
                for index in range(len(commands) - width + 1)
            ), sequence)
        self.assertLess(commands.index("wake"), commands.index("ready"))

    def test_optional_groups_are_fixture_and_safety_validated(self) -> None:
        self.assertEqual((), contract.validate_contract())
        self.assertEqual({"NO_SENSOR_OK"}, contract.OPTIONAL_GROUP_FIXTURES["stress"])
        self.assertEqual({"SENSOR_REQUIRED"}, contract.OPTIONAL_GROUP_FIXTURES["sample_rate"])
        self.assertIn(("sd", "sd status"), contract.SAFE_COMPOUND_BRANCHES)


class ClassifierTests(unittest.TestCase):
    def test_wake_is_a_job_or_an_explicit_already_awake_result(self) -> None:
        scheduled = (
            "CLI scheduled: command=wake session=0 operation=9 deadline_ms=2100 mask=0x00\n"
            "Operation result: operation=9 kind=WAKE outcome=SUCCESS effects=0x03 "
            "effects_names=READ_SIDE_EFFECTS|PARTIAL_WRITE revision=1 completed_ms=101 "
            "phase=WRITE_FINAL_CONFIG reg=0x1A channel=255 transfers=5 maximum=5 "
            "code=0 detail=0 msg=OK\n"
            "CLI result: command=wake session=0 outcome=SUCCESS code=0\n> "
        )
        self.assertEqual("PASS", runner.classify_command("wake", scheduled, False)[0])
        already_awake = (
            "wake already_active=1\n  Status: OK (code=0, detail=0)\n"
            "CLI result: command=wake session=0 outcome=SUCCESS code=0\n> "
        )
        self.assertEqual("PASS", runner.classify_command("wake", already_awake, False)[0])
        rejected = {
            "old one-write envelope": "CLI result: command=wake outcome=SUCCESS code=0\n> ",
            "already awake without token": (
                "CLI result: command=wake session=0 outcome=SUCCESS code=0\n> "
            ),
            "already awake but failed": (
                "wake already_active=1\n"
                "CLI result: command=wake session=0 outcome=FAILED code=4\n> "
            ),
            "failed wake job": scheduled.replace(
                "CLI result: command=wake session=0 outcome=SUCCESS code=0",
                "CLI result: command=wake session=0 outcome=FAILED code=17",
            ),
        }
        for label, output in rejected.items():
            with self.subTest(label=label):
                self.assertEqual("FAIL", runner.classify_command("wake", output, False)[0])

    def test_wake_terminal_result_must_be_internally_consistent(self) -> None:
        def wake_result(maximum: int, effects: str, names: str, phase: str) -> str:
            return (
                f"Operation result: operation=9 kind=WAKE outcome=SUCCESS effects={effects} "
                f"effects_names={names} revision=1 completed_ms=101 phase={phase} "
                f"reg=0x1A channel=255 transfers={maximum} maximum={maximum} "
                "code=0 detail=0 msg=OK\n> "
            )

        for maximum in (5, 9):
            with self.subTest(maximum=maximum):
                output = wake_result(maximum, "0x03", "READ_SIDE_EFFECTS|PARTIAL_WRITE",
                                     "WRITE_FINAL_CONFIG")
                self.assertEqual("PASS", runner.classify_command("result", output, False)[0])
        inconsistent = (
            wake_result(3, "0x03", "READ_SIDE_EFFECTS|PARTIAL_WRITE", "WRITE_FINAL_CONFIG"),
            wake_result(5, "0x02", "PARTIAL_WRITE", "WRITE_FINAL_CONFIG"),
            wake_result(5, "0x03", "READ_SIDE_EFFECTS|PARTIAL_WRITE", "DRAIN_STALE_DATA"),
        )
        for output in inconsistent:
            with self.subTest(output=output):
                self.assertEqual("FAIL", runner.classify_command("result", output, False)[0])

    def test_restart_during_any_command_cannot_pass(self) -> None:
        for framework in ("Arduino", "Native ESP-IDF"):
            banner = f"=== LDC161x {framework} Diagnostic Bring-up Example ===\n"
            for command, output in (
                ("version", version_output()),
                ("init", async_output("init", 42)),
                ("wake", async_output("wake", 0)),
            ):
                with self.subTest(framework=framework, command=command):
                    status, reason = runner.classify_command(
                        command, banner + output, False,
                        expected_failure_patterns=runner.compile_token_patterns(["Diagnostic"]),
                    )
                    self.assertEqual("FAIL", status)
                    self.assertIn("restart", reason)

    def test_informational_commands_do_not_require_fake_result_envelopes(self) -> None:
        status, reason = runner.classify_command("ver", version_output(), False)
        self.assertEqual("PASS", status, reason)
        status, _ = runner.classify_command(
            "version", "version=3.0.0 firmware_git=abcdef1 firmware_status=clean\n", False
        )
        self.assertEqual("FAIL", status)
        self.assertEqual("PASS", runner.classify_command("cfg", cfg_output(), False)[0])

    def test_version_rejects_malformed_build_timestamps(self) -> None:
        valid = "build_timestamp=2026-08-30T12:34:56"
        malformed = (
            "build_timestamp=unknown-dateTunknown-time",
            "build_timestamp=2026-08-30 12:34:56",
            "build_timestamp=2026-08-30T12:34",
        )
        for replacement in malformed:
            with self.subTest(timestamp=replacement):
                output = version_output().replace(valid, replacement)
                self.assertEqual(
                    "FAIL", runner.classify_command("version", output, False)[0]
                )

    def test_complete_frozen_no_sensor_golden_matrix_classifies(self) -> None:
        outputs = base_golden_outputs()
        self.assertEqual(set(contract.NO_SENSOR_COMMANDS), set(outputs))
        for command in contract.NO_SENSOR_COMMANDS:
            with self.subTest(command=command):
                status, reason = runner.classify_command(
                    command, outputs[command], False, fixture="no-sensor"
                )
                self.assertEqual("PASS", status, reason)

    def test_help_and_result_golden_fields_are_not_optional(self) -> None:
        outputs = base_golden_outputs()
        self.assertEqual(
            "FAIL",
            runner.classify_command(
                "help", outputs["help"].replace("command_count=71\n", ""), False
            )[0],
        )
        self.assertEqual(
            "FAIL",
            runner.classify_command(
                "result", outputs["result"].replace("maximum=26 ", ""), False
            )[0],
        )

    def test_result_accepts_reachable_success_for_each_job_kind(self) -> None:
        config_jobs = {
            "INITIALIZE": (15, 25),
            "APPLY_CONFIG": (13, 23),
            "RESET_AND_REAPPLY": (16, 26),
        }
        outputs = []
        for kind, maxima in config_jobs.items():
            for maximum in maxima:
                outputs.append(
                    "Operation result: operation=7 "
                    f"kind={kind} outcome=SUCCESS effects=0x02 "
                    "effects_names=PARTIAL_WRITE revision=1 completed_ms=99 "
                    "phase=WRITE_MUX_CONFIG reg=0x1B channel=255 "
                    f"transfers={maximum} maximum={maximum} "
                    "code=0 detail=0 msg=OK\n> "
                )
        for maximum in (4, 6, 8, 10):
            outputs.append(
                "Operation result: operation=8 kind=ACQUIRE outcome=SUCCESS "
                "effects=0x01 effects_names=READ_SIDE_EFFECTS revision=1 "
                "completed_ms=100 phase=READ_STATUS_AFTER reg=0x18 channel=255 "
                f"transfers={maximum} maximum={maximum} "
                "code=0 detail=0 msg=OK\n> "
            )
        for output in outputs:
            with self.subTest(output=output):
                status, reason = runner.classify_command("result", output, False)
                self.assertEqual("PASS", status, reason)

    def test_result_rejects_unreachable_or_contradictory_success_evidence(self) -> None:
        result = base_golden_outputs()["result"]
        acquire = (
            "Operation result: operation=8 kind=ACQUIRE outcome=SUCCESS "
            "effects=0x01 effects_names=READ_SIDE_EFFECTS revision=1 "
            "completed_ms=100 phase=READ_STATUS_AFTER reg=0x18 channel=255 "
            "transfers=4 maximum=4 code=0 detail=0 msg=OK\n> "
        )
        malformed = (
            result.replace("operation=7", "operation=0"),
            result.replace("revision=1", "revision=0"),
            result.replace("outcome=SUCCESS", "outcome=FAILED"),
            result.replace("code=0", "code=1"),
            result.replace("detail=0", "detail=-9300"),
            result.replace("msg=OK", "msg=I2C failure"),
            result.replace("effects=0x02", "effects=0x00"),
            result.replace("effects_names=PARTIAL_WRITE", "effects_names=NONE"),
            result.replace("phase=WRITE_MUX_CONFIG", "phase=COMPLETE"),
            result.replace("reg=0x1B", "reg=0x18"),
            result.replace("channel=255", "channel=0"),
            result.replace("transfers=26 maximum=26", "transfers=25 maximum=26"),
            result.replace("transfers=26 maximum=26", "transfers=27 maximum=27"),
            result.replace("kind=RESET_AND_REAPPLY", "kind=UNKNOWN"),
            acquire.replace("effects=0x01", "effects=0x00"),
            acquire.replace("effects_names=READ_SIDE_EFFECTS", "effects_names=NONE"),
            acquire.replace("phase=READ_STATUS_AFTER", "phase=READ_DATA_LSB"),
            acquire.replace("reg=0x18", "reg=0x1B"),
            acquire.replace("channel=255", "channel=0"),
            acquire.replace("transfers=4 maximum=4", "transfers=5 maximum=5"),
        )
        for output in malformed:
            with self.subTest(output=output):
                self.assertEqual(
                    "FAIL", runner.classify_command("result", output, False)[0]
                )

    def test_register_evidence_requires_current_metadata_and_success_status(self) -> None:
        outputs = base_golden_outputs()
        manufacturer = outputs["reg 0x7E"]
        write = outputs["wreg 0x1A 0x3481 confirm"]
        malformed = (
            ("reg 0x7E", manufacturer.replace("reserved_valid=1", "reserved_valid=0")),
            (
                "reg 0x7E",
                manufacturer.replace(
                    "  Status: \x1b[32mOK\x1b[0m (code=0, detail=0)\n", ""
                ),
            ),
            ("reg 0x7E", manufacturer.replace("value=0x5449", "value=0x3055")),
            ("reg 0x7E", manufacturer.replace("match=1", "match=0")),
            (
                "reg 0x7E",
                manufacturer.splitlines()[0] + "\n" + manufacturer,
            ),
            ("wreg 0x1A 0x3481 confirm", write.replace(" name=CONFIG", "")),
            (
                "wreg 0x1A 0x3481 confirm",
                write.replace(
                    "  Status: \x1b[32mOK\x1b[0m (code=0, detail=0)\n", ""
                ),
            ),
        )
        for command, output in malformed:
            with self.subTest(command=command, output=output):
                status, reason = runner.classify_command(command, output, False)
                self.assertEqual("FAIL", status, reason)

    def test_detailed_help_and_color_normalization_match_contract(self) -> None:
        detailed = (
            "help command=version aliases=ver section=Common "
            "execution=CACHE_ONLY safety=SAFE fixture=ANY busy_allowed=1 "
            "evidence=version firmware_git firmware_status build_timestamp\n"
            "  synopsis: version / ver\n  Show build provenance\n"
            "command_count=71\n> "
        )
        status, reason = runner.classify_command("help ver", detailed, False)
        self.assertEqual("PASS", status, reason)

        colored = help_output().replace(
            "=== LDC161x CLI ===", "\x1b[36m=== LDC161x CLI ===\x1b[0m"
        )
        results = [
            {"command": "help", "status": "PASS", "output": colored},
            {"command": "help", "status": "PASS", "output": help_output()},
        ]
        runner.append_matrix_consistency_results(results)
        self.assertEqual(2, len(results))
        results[1]["output"] = str(results[1]["output"]).replace(
            "description", "changed", 1
        )
        runner.append_matrix_consistency_results(results)
        self.assertEqual("FAIL", results[-1]["status"])

    def test_async_session_envelopes_must_match(self) -> None:
        output = async_output("init", 42)
        between = output.split("CLI scheduled:", 1)[1].split("CLI result:", 1)[0]
        self.assertNotIn(">", between)
        self.assertEqual(1, output.count("> "))
        self.assertEqual("PASS", runner.classify_command("init", output, False)[0])
        self.assertEqual(
            "FAIL",
            runner.classify_command("init", output.replace("session=42 outcome", "session=43 outcome"), False)[0],
        )
        self.assertEqual(
            "FAIL",
            runner.classify_command("init", output.replace("outcome=SUCCESS", "outcome=FAILED"), False)[0],
        )

    def test_probe_and_selftest_require_distinct_evidence(self) -> None:
        probe = probe_output()
        self.assertEqual("PASS", runner.classify_command("probe", probe, False)[0])
        self.assertEqual("FAIL", runner.classify_command("selftest", probe, False)[0])
        selftest = async_output(
            "selftest", 9, "Selftest result: pass=8 fail=0 skip=1\n"
        )
        self.assertEqual("PASS", runner.classify_command("selftest", selftest, False)[0])

    def test_complete_cfg_and_progress_evidence(self) -> None:
        self.assertEqual("PASS", runner.classify_command("cfg", cfg_output(), False)[0])
        missing_channel = cfg_output().replace(
            "  channel=3 selected=0 rcount=1238 settle_count=10 fin_divider=2 "
            "fref_divider=2 offset=0 drive_code=10 drive_ua=60 "
            "sensor_min_hz=100000 sensor_max_hz=5000000\n",
            "",
            1,
        )
        self.assertEqual(
            "FAIL", runner.classify_command("cfg", missing_channel, False)[0]
        )
        progress = sync_output(
            "job",
            "job active=0 operation=0 kind=NONE phase=NONE transfers=0 maximum=0 "
            "requested=0x00 completed=0x00 deadline_ms=0 effects=0x00 "
            "effects_names=NONE revision=0\n"
            "session active=0 id=0 kind=NONE phase=NONE phase_code=0 "
            "completed=0/0 pass=0 fail=0 skip=0\n",
        )
        self.assertEqual("PASS", runner.classify_command("progress", progress, False)[0])

    def test_cfg_duplicate_views_are_semantically_self_consistent(self) -> None:
        malformed = (
            cfg_output().replace(
                "variant=LDC1614 variant_channels=4",
                "variant=LDC1612 variant_channels=4", 1,
            ),
            cfg_output().replace(
                "binding address=0x2A variant=LDC1614",
                "binding address=0x2B variant=LDC1614", 1,
            ),
            cfg_output().replace("channel=0 selected=1", "channel=0 selected=0", 1),
            cfg_output().replace("error_config=0xF8FD", "error_config=0x0000", 1),
        )
        for output in malformed:
            with self.subTest(output=output[:120]):
                status, reason = runner.classify_command("cfg", output, False)
                self.assertEqual("FAIL", status, reason)

    def test_requested_values_cannot_be_satisfied_by_stale_echoes(self) -> None:
        cases = {
            "color off": "color enabled=1\n> ",
            "verbose 0": "verbose enabled=1\n> ",
            "mode single 1": (
                "mode=single channel=0 count=1\n"
                "CLI preview: field=mode dirty=1 valid=unknown channel=none "
                "outcome=STAGED code=0 i2c_attempts=0\n> "
            ),
            "refclk external 40000000 100": (
                "source=internal hz=40000000 ppm=100\n"
                "CLI preview: field=refclk dirty=1 valid=unknown channel=none "
                "outcome=STAGED code=0 i2c_attempts=0\n> "
            ),
            "rcount 1 1238": (
                "channel=0 value=1238\n"
                "CLI preview: field=rcount dirty=1 valid=unknown channel=none "
                "outcome=STAGED code=0 i2c_attempts=0\n> "
            ),
            "errors none": config_golden_output("errors all"),
            "initdrive 1": "channel=0 init_drive_code=10 microamps=60 code=0\n> ",
            "driveua 1": "code=0 microamps=16\n> ",
            "reg 0x7F": "register=0x7E value=0x5449 code=0\n> ",
            "wreg 0x1A 0x3482 confirm": (
                "register=0x1A value=0x3481 code=0\n> "
            ),
            "decode status 0x0041": (
                "decode kind=status decoded_status=0x0040 observed=1 raw=0x0040\n> "
            ),
            "freq desired 0 0x0100001": (
                "profile=desired channel=0 raw=0x0100000 "
                "frequency_hz=1000.000000 code=0\n> "
            ),
            "timing desired 0x02": (
                "profile=desired mask=0x01 wake_settle_us=10 conversion_us=20 "
                "sequential_frame_us=30 acquisition_transfers=4 code=0\n> "
            ),
            "sd release confirm": (
                "sd state=asserted outcome=SUCCESS code=0\n> "
            ),
            "read 0x02": async_output(
                "read", 99,
                "batch type=SEQUENTIAL_READOUT selected=0x01 valid=0x01 "
                "fresh=0x01 error=0x00 newer_pending=0x00 revision=1 "
                "completed_ms=1 simultaneous=0\n"
                "status_before=0x0040 observed=1 raw=0x0040\n"
                "status_after=0x0000 observed=1 raw=0x0000\n",
            ),
        }
        for command, output in cases.items():
            with self.subTest(command=command):
                status, reason = runner.classify_command(
                    command, output, False, fixture="no-sensor"
                )
                self.assertEqual("FAIL", status, reason)

    def test_diagnostics_and_progress_reject_impossible_counters(self) -> None:
        outputs = base_golden_outputs()
        session_record = (
            "session active=0 id=0 kind=NONE phase=NONE phase_code=0 "
            "completed=0/0 pass=0 fail=0 skip=0\n"
        )
        malformed = (
            ("diag", outputs["diag"].replace("success=10", "success=9")),
            ("diag", outputs["diag"].replace("last_code=0", "last_code=7")),
            ("job", outputs["job"].replace("transfers=0 maximum=0",
                                            "transfers=2 maximum=1")),
            ("job", outputs["job"].replace("completed=0x00", "completed=0x02")),
            ("job", outputs["job"].replace(" phase_code=0", "")),
            ("job", outputs["job"].replace(
                "completed=0/0 pass=0 fail=0 skip=0",
                "completed=1/1 pass=0 fail=0 skip=0",
            )),
            ("job", outputs["job"].replace(session_record, session_record * 2)),
            ("result", outputs["result"].replace("transfers=26 maximum=26",
                                                  "transfers=27 maximum=26")),
        )
        for command, output in malformed:
            with self.subTest(command=command):
                status, reason = runner.classify_command(command, output, False)
                self.assertEqual("FAIL", status, reason)

    def test_no_sensor_flags_are_narrowly_tolerated(self) -> None:
        output = status_output()
        self.assertEqual("FAIL", runner.classify_command("status", output, False)[0])
        self.assertEqual(
            "PASS", runner.classify_command("status", output, False, fixture="no-sensor")[0]
        )
        broken = output.replace("> ", "I2C_TIMEOUT code=17\n> ")
        status, reason = runner.classify_command("status", broken, False, fixture="no-sensor")
        self.assertEqual("FAIL", status)
        self.assertTrue(reason.startswith("matched failure pattern:"), reason)

    def test_ansi_status_and_no_sensor_quality_counters_are_parsed(self) -> None:
        colored_status = status_output().replace(
            "Status: OK", "Status: \x1b[32mOK\x1b[0m"
        )
        self.assertEqual(
            "PASS",
            runner.classify_command(
                "status", colored_status, False, fixture="no-sensor"
            )[0],
        )
        stress = async_output(
            "stress", 17,
            "Stress result: requested=25 ok=25 fail=0 elapsed_ms=100 hz=250.0\n"
            "session_channel=0 selected=25 valid=0 fresh=25 error=25 "
            "newer_pending=3 bounds_fail=25\n",
        )
        self.assertEqual(
            "PASS",
            runner.classify_command(
                "stress 25 0x01", stress, False, fixture="no-sensor"
            )[0],
        )
        self.assertEqual(
            "FAIL", runner.classify_command("stress 25 0x01", stress, False)[0]
        )

    def test_timeouts_and_explicit_failure_tokens_never_pass(self) -> None:
        self.assertEqual("FAIL", runner.classify_command("version", version_output(), True)[0])
        self.assertEqual(
            "FAIL", runner.classify_command("version", version_output() + "[FAIL]\n", False)[0]
        )
        self.assertEqual(
            "FAIL",
            runner.classify_command(
                "version", version_output().removesuffix("> "), False
            )[0],
        )

    def test_version_parser_accepts_frozen_equals_and_legacy_colon(self) -> None:
        self.assertEqual("3.0.0", runner.firmware_version_from_transcript(version_output()))
        self.assertEqual(
            "3.0.0",
            runner.firmware_version_from_transcript("library version: 3.0.0\n"),
        )
        self.assertEqual("unknown", runner.firmware_version_from_transcript("version unknown"))

    def test_invalid_input_matrix_requires_exact_usage_and_no_job_admission(self) -> None:
        self.assertIn("rcount 0 4", runner.INVALID_INPUT_COMMANDS)
        self.assertIn("rcount 0 65536", runner.INVALID_INPUT_COMMANDS)
        self.assertNotIn("rcount 0 255", runner.INVALID_INPUT_COMMANDS)
        for command, pattern in runner.INVALID_INPUT_EVIDENCE_PATTERNS.items():
            synopsis = contract.COMMAND_BY_NAME[command.split(" ", 1)[0]].synopses[0]
            output = f"[E] usage: {synopsis}\n> "
            with self.subTest(command=command):
                self.assertIsNotNone(pattern.search(output))
                self.assertEqual("PASS", runner.classify_command(command, output, False)[0])
                self.assertEqual(
                    "FAIL",
                    runner.classify_command(
                        command,
                        output.replace(synopsis, "wrong") +
                        f"CLI scheduled: command={command.split()[0]} session=1\n",
                        False,
                    )[0],
                )

    def test_gated_command_formats_parse_but_unavailable_sd_does_not_pass(self) -> None:
        gated = {
            "addr": "address=0x2A build_profile_only=1\n> ",
            "variant": "variant=LDC1614 variant_channels=4 build_profile_only=1\n> ",
            "intb": "intb asserted=1 code=0\n> ",
            "initdrive 0": "channel=0 init_drive_code=12 microamps=96 code=0\n> ",
            "drive 0 12": (
                "channel=0 code=12\nCLI preview: field=drive dirty=1 valid=unknown "
                "channel=none outcome=STAGED code=0 i2c_attempts=0\n> "
            ),
            "sensorbounds 0 1000 2000": (
                "channel=0 low_hz=1000 high_hz=2000\n"
                "CLI preview: field=sensorbounds dirty=1 valid=unknown channel=none "
                "outcome=STAGED code=0 i2c_attempts=0\n> "
            ),
            "sd status": "sd state=released outcome=SUCCESS code=0\n> ",
        }
        for command, output in gated.items():
            with self.subTest(command=command):
                status, reason = runner.classify_command(command, output, False)
                self.assertEqual("PASS", status, reason)
        self.assertEqual(
            "FAIL",
            runner.classify_command(
                "sd status", "sd state=unavailable outcome=SKIP code=0\n> ", False
            )[0],
        )

    def test_sensor_and_commit_output_contracts_are_exact(self) -> None:
        batch = (
            "batch type=SEQUENTIAL_READOUT selected=0x01 valid=0x01 fresh=0x01 "
            "error=0x00 newer_pending=0x00 revision=1 completed_ms=10 simultaneous=0\n"
            "status_before=0x0048 observed=1 raw=0x0048 drdy=1 unread=0x01 err_ch=255 ur=0 or=0 wd=0 ah=0 al=0 zc=0\n"
            "status_after=0x0000 observed=1 raw=0x0000 drdy=0 unread=0x00 err_ch=255 ur=0 or=0 wd=0 ah=0 al=0 zc=0\n"
            "sample channel=0 msb=0x0123 lsb=0x4567 raw=0x1234567 raw28=0x1234567 "
            "quality=0x0001 quality_names=FRESH frequency_hz=3057777.691633 bounds=PASS\n> "
        )
        outputs = {
            "last": batch,
            "last 0": batch,
            "watch 0x01 2": async_output(
                "watch", 20,
                "Watch results: requested=2 completed=2 failed=0 elapsed_ms=20\n",
            ),
            "samplerate 0 2": samplerate_output(),
            "profile commit confirm": (
                "profile_commit=COMMITTED config_revision=2 applied=DIRTY "
                "i2c_attempts=0\n  Status: OK (code=0, detail=0)\n> "
            ),
        }
        for command, output in outputs.items():
            with self.subTest(command=command):
                status, reason = runner.classify_command(command, output, False)
                self.assertEqual("PASS", status, reason)

        for invalid in (
            batch.replace("3057777.691633 bounds=PASS", "unavailable bounds=UNKNOWN frequency_code=2"),
            batch.replace("bounds=PASS", "bounds=OUT_OF_RANGE"),
            batch.replace("quality_names=FRESH frequency_hz=3057777.691633", "quality_names=FRESH"),
        ):
            self.assertEqual("FAIL", runner.classify_command("last 0", invalid, False)[0])

    def test_counted_command_summaries_must_reconcile_with_request(self) -> None:
        cases = {
            "stress 25 0x01": async_output(
                "stress", 31,
                "Stress result: requested=1 ok=1 fail=0 elapsed_ms=10 hz=100.0\n",
            ),
            "stress_mix 25 0x01 confirm": async_output(
                "stress_mix", 32,
                "StressMix results: requested=25 ok=24 fail=0 elapsed_ms=10\n",
            ),
            "watch 0x01 25": async_output(
                "watch", 33,
                "Watch results: requested=24 completed=24 failed=0 elapsed_ms=10\n",
            ),
            "samplerate 0 25": async_output(
                "samplerate", 34,
                "SampleRate result: requested=25 ok=24 fail=0 elapsed_ms=10 "
                "hz=2400.0 ready_checks=24 ready_status_raw=0x0040\n",
            ),
            "soak 2 0x01": async_output(
                "soak", 35,
                "Soak results: seconds=2 cycles=2 ok=2 fail=0 elapsed_ms=1000\n",
            ),
        }
        for command, output in cases.items():
            with self.subTest(command=command):
                status, reason = runner.classify_command(
                    command, output, False, fixture="no-sensor"
                )
                self.assertEqual("FAIL", status, reason)

    def test_work_summaries_cannot_pass_zero_or_inconsistent_work(self) -> None:
        cases = {
            "discover": async_output(
                "discover", 40,
                "discover tested=2 responding=1 matched=1 mismatched=0 "
                "failed=1 variant=UNKNOWN code=0\n",
            ),
            "dump config": async_output(
                "dump", 41, "dump complete scope=config count=0 failures=0\n"
            ),
            "dump all confirm": async_output(
                "dump", 42, "dump complete scope=config count=36 failures=0\n"
            ),
            "verify": async_output(
                "verify", 43,
                "verify complete checked=0 matched=0 mismatched=0 read_failures=0\n",
            ),
            "selftest": async_output(
                "selftest", 44, "Selftest result: pass=0 fail=0 skip=9\n"
            ),
        }
        for command, output in cases.items():
            with self.subTest(command=command):
                status, reason = runner.classify_command(command, output, False)
                self.assertEqual("FAIL", status, reason)

    def test_arduino_discovery_requires_exact_ambiguous_nack_provenance(self) -> None:
        discovery = base_golden_outputs()["discover"]
        self.assertEqual(
            "PASS", runner.classify_command("discover", discovery, False)[0]
        )
        for broken in (
            discovery.replace("code=14 detail=259", "code=18 detail=259"),
            discovery.replace("code=14 detail=259", "code=14 detail=0"),
        ):
            with self.subTest(output=broken):
                self.assertEqual(
                    "FAIL", runner.classify_command("discover", broken, False)[0]
                )

    def test_reported_rates_and_readiness_must_reconcile(self) -> None:
        cases = (
            (
                "stress 25 0x01",
                async_output(
                    "stress", 50,
                    "Stress result: requested=25 ok=25 fail=0 "
                    "elapsed_ms=100 hz=1.0\n",
                ),
            ),
            (
                "samplerate 0 2",
                async_output(
                    "samplerate", 51,
                    "SampleRate result: requested=2 ok=2 fail=0 elapsed_ms=20 "
                    "hz=100.000000 ready_checks=1 ready_status_raw=0x0040\n",
                ),
            ),
            (
                "samplerate 0 2",
                async_output(
                    "samplerate", 52,
                    "SampleRate result: requested=2 ok=2 fail=0 elapsed_ms=20 "
                    "hz=100.000000 ready_checks=2 ready_status_raw=0x0000\n",
                ),
            ),
            (
                "stress_id 2",
                async_output(
                    "stress_id", 53,
                    "IdentityStress result: requested=2 completed=2 ok=2 fail=0 "
                    "first_failure_iteration=-1 elapsed_ms=0 hz=0.000000\n",
                ),
            ),
        )
        for command, output in cases:
            with self.subTest(command=command, output=output):
                status, reason = runner.classify_command(command, output, False)
                self.assertEqual("FAIL", status, reason)

    def test_new_bus_and_stress_evidence_rejects_false_success(self) -> None:
        discovery = base_golden_outputs()["discover"]
        cases = (
            (
                "discover",
                discovery.replace("matched=1 mismatched=0", "matched=2 mismatched=0"),
            ),
            (
                "discover",
                discovery.replace("0x2B strap=ADDR_VDD", "0x2B strap=ADDR_GND"),
            ),
            (
                "busfreq 100000 confirm",
                "busfreq previous_hz=400000 requested_hz=100000 "
                "active_hz=400000 reinitialized=0 outcome=SUCCESS code=0\n> ",
            ),
            (
                "bus",
                base_golden_outputs()["bus"].replace("open=1", "open=0"),
            ),
            (
                "xfer stats",
                "xfer write=1 write_read=2 discover=3 total=5 failures=0 "
                "last_code=0 outcome=SUCCESS code=0\n> ",
            ),
            (
                "stress_id 3",
                async_output(
                    "stress_id", 70,
                    "IdentityStress result: requested=2 completed=2 ok=2 fail=0 "
                    "first_failure_iteration=-1 elapsed_ms=20 hz=100.000000\n",
                ),
            ),
            (
                "stress_reset 3 confirm",
                async_output(
                    "stress_reset", 71,
                    "ResetStress result: requested=3 completed=2 ok=2 fail=0 "
                    "first_failure_iteration=-1 elapsed_ms=20\n",
                ),
            ),
            (
                "stress_busfreq 3 confirm",
                async_output(
                    "stress_busfreq", 72,
                    "BusFrequencyStress result: requested=3 completed=3 ok=3 fail=0 "
                    "initial_hz=400000 active_hz=100000 restored_hz=100000 "
                    "restore_code=0 first_failure_iteration=-1 elapsed_ms=90\n",
                ),
            ),
        )
        for command, output in cases:
            with self.subTest(command=command):
                status, reason = runner.classify_command(command, output, False)
                self.assertEqual("FAIL", status, reason)

    def test_xfer_reset_and_assert_have_exact_counter_contracts(self) -> None:
        reset = (
            "xfer write=0 write_read=0 discover=0 total=0 failures=0 "
            "last_code=0 outcome=SUCCESS code=0\n> "
        )
        self.assertEqual("PASS", runner.classify_command("xfer reset", reset, False)[0])
        assertion = (
            "xfer_assert expected_write=1 actual_write=1 expected_write_read=2 "
            "actual_write_read=2 expected_discover=3 actual_discover=3 "
            "expected_total=6 actual_total=6 outcome=SUCCESS code=0\n> "
        )
        self.assertEqual(
            "PASS",
            runner.classify_command("xfer assert 1 2 3 6", assertion, False)[0],
        )
        self.assertEqual(
            "FAIL",
            runner.classify_command("xfer assert 1 2 3 5", assertion, False)[0],
        )
        failed_assertion = (
            "xfer_assert expected_write=1 actual_write=2 expected_write_read=2 "
            "actual_write_read=2 expected_discover=3 actual_discover=3 "
            "expected_total=6 actual_total=7 outcome=FAILED code=3\n> "
        )
        self.assertEqual(
            "FAIL",
            runner.classify_command(
                "xfer assert 1 2 3 6", failed_assertion, False
            )[0],
        )
        failed_outcome_only = assertion.replace(
            "outcome=SUCCESS code=0", "outcome=FAILED code=3"
        )
        self.assertEqual(
            "FAIL",
            runner.classify_command(
                "xfer assert 1 2 3 6", failed_outcome_only, False
            )[0],
        )


class CheckerRobustnessTests(unittest.TestCase):
    def test_bounded_parser_checker_captures_semantic_parameter_name(self) -> None:
        valid = """bool parseUnsigned(const char* text, uint64_t ceiling, uint64_t& value) {
  uint64_t parsed = 0;
  if (text == nullptr || parsed > ceiling) return false;
  value = parsed;
  return true;
}
"""
        cli_checker.require_bounded_unsigned_parser(valid)
        invalid = valid.replace("parsed > ceiling", "parsed > UINT64_MAX")
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaises(SystemExit):
            cli_checker.require_bounded_unsigned_parser(invalid)

    def test_ambiguous_transaction_mapping_checker_rejects_bus_classification(self) -> None:
        valid = """LDC161x::Status mapTransactionErr(esp_err_t error, const char* context) {
  if (error == ESP_ERR_INVALID_STATE) {
    return LDC161x::Status::Error(LDC161x::Err::I2C_ERROR, context, error);
  }
  return mapEspErr(error, context);
}
"""
        cli_checker.require_ambiguous_transaction_mapping(valid)
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaises(SystemExit):
            cli_checker.require_ambiguous_transaction_mapping(
                valid.replace("Err::I2C_ERROR", "Err::I2C_BUS")
            )

    def test_invalid_input_matrix_requires_clean_idle_state(self) -> None:
        clean = {
            "command": "state", "status": "PASS",
            "output": (
                "state bound=1 applied=APPLIED_ACTIVE profile_dirty=0 "
                "session_kind=NONE active=0 pending_result=0\n> "
            ),
        }
        prefix = [{
            "command": "xfer assert 0 0 0 0", "status": "PASS", "output": "> ",
        }]
        accepted = [*prefix, clean]
        runner.append_matrix_consistency_results(accepted)
        self.assertEqual(2, len(accepted))

        corrupted = [
            *prefix,
            {**clean, "output": clean["output"].replace(
                "profile_dirty=0", "profile_dirty=1"
            )},
        ]
        runner.append_matrix_consistency_results(corrupted)
        self.assertEqual("FAIL", corrupted[-1]["status"])
        self.assertEqual("expect-invalid-input-state", corrupted[-1]["command"])


class MatrixAndSummaryTests(unittest.TestCase):
    def test_config_matrix_covers_every_safe_setting_and_restores_cache(self) -> None:
        commands = runner.configuration_matrix_commands(4)
        for command in (
            "mode single 0", "mode seq 2", "mode seq 3", "mode seq 4",
            "refclk internal 40000000 100", "refclk external 40000000 100",
            "deglitch 1", "deglitch 3", "deglitch 10", "deglitch 33",
            "activation full", "activation low", "timeout 1", "timeout 4294967295",
            "rp 0", "rp 1", "autoamp 0", "autoamp 1",
            "highcurrent 0", "highcurrent 1", "intbconfig 0", "intbconfig 1",
            "errors show", "errors none", "errors all",
        ):
            self.assertIn(command, commands)
        for route in runner.ERROR_ROUTE_NAMES:
            self.assertIn(f"error {route} 1", commands)
        for channel in range(4):
            for command in (
                f"rcount {channel} 5", f"rcount {channel} 65535",
                f"settle {channel} 0", f"settle {channel} 65535",
                f"findiv {channel} 1", f"findiv {channel} 15",
                f"frefdiv {channel} 1", f"frefdiv {channel} 1023",
                f"offset {channel} 0", f"offset {channel} 65535",
            ):
                self.assertIn(command, commands)
        self.assertEqual(
            ["profile reset", "profile validate", "profile discard", "drv"],
            commands[-4:],
        )
        for command in commands:
            with self.subTest(golden=command):
                output = config_golden_output(command)
                status, reason = runner.classify_command(
                    command, output, False, fixture="no-sensor"
                )
                self.assertEqual("PASS", status, reason)

    def test_config_and_invalid_input_categories_are_explicit_opt_ins(self) -> None:
        result = runner.make_result(runner.parse_args([
            "--dry-run", "--fixture", "no-sensor", "--include-config-matrix",
            "--include-invalid-inputs",
        ]))
        self.assertIn("mode seq 4", result["commands"])
        self.assertIn("driveua 32", result["commands"])
        matrix_end = result["commands"].index("drv", len(contract.NO_SENSOR_COMMANDS))
        self.assertEqual("profile discard", result["commands"][matrix_end - 1])

    def test_every_configuration_matrix_echo_matches_its_command(self) -> None:
        for command in runner.configuration_matrix_commands(4):
            with self.subTest(command=command):
                output = config_golden_output(command)
                status, reason = runner.classify_command(command, output, False)
                self.assertEqual("PASS", status, reason)

    def test_physical_fixture_gates_are_always_visible_as_not_run(self) -> None:
        result = runner.make_result(runner.parse_args([
            "--dry-run", "--fixture", "no-sensor",
        ]))
        skipped = {item["name"]: item["reason"] for item in result["skipped_optional_tests"]}
        for name in (
            "address_0x2B", "variant_LDC1612", "sensor_measurement_quality",
            "sample_rate_benchmark", "cached_last_sample", "intb_observation",
            "sd_shutdown_wake", "drive_current_tuning", "active_job_cancellation",
        ):
            self.assertIn(name, skipped)
            self.assertIn("NOT_RUN", skipped[name])

        alternate_fixture = runner.make_result(runner.parse_args([
            "--dry-run", "--fixture", "no-sensor", "--address", "0x2B",
            "--channel-count", "2", "--include-address-0x2b",
        ]))
        alternate_skips = {
            item["name"] for item in alternate_fixture["skipped_optional_tests"]
        }
        self.assertNotIn("address_0x2B", alternate_skips)
        self.assertNotIn("variant_LDC1612", alternate_skips)

    def test_requested_wired_fixture_commands_are_actually_scheduled(self) -> None:
        result = runner.make_result(runner.parse_args([
            "--dry-run", "--include-sd", "--include-intb",
            "--include-drive-tuning",
        ]))
        for command in (
            "sd status", "sd assert confirm", "sd release confirm", "intb",
            "initdrive 0", "driveua 0",
        ):
            self.assertIn(command, result["commands"])
        skipped = {
            item["name"] for item in result["skipped_optional_tests"]
        }
        self.assertNotIn("sd_shutdown_wake", skipped)
        self.assertNotIn("intb_observation", skipped)
        self.assertNotIn("drive_current_tuning", skipped)

    def test_stress_is_scheduled_for_both_profiles(self) -> None:
        for profile in ("arduino", "idf"):
            args = runner.parse_args([
                "--profile", profile, "--dry-run", "--include-stress", "--stress-count", "25"
            ])
            result = runner.make_result(args)
            expected = [
                "stress 25 0x01", "stress_mix 25 0x01 confirm",
                "stress_id 25", "soak 2 0x01",
            ]
            stress_index = result["commands"].index("stress 25 0x01")
            self.assertEqual("wake", result["commands"][stress_index - 1])
            self.assertEqual(expected, result["commands"][stress_index:stress_index + 4])
            self.assertEqual("drv", result["commands"][stress_index + 4])
            self.assertFalse(any(item["name"] == "stress" for item in result["skipped_optional_tests"]))

            stress_outputs = {
                expected[0]: async_output(
                    "stress", 10,
                    "Stress result: requested=25 ok=25 fail=0 elapsed_ms=100 hz=250.000000\n",
                ),
                expected[1]: async_output(
                    "stress_mix", 11,
                    "StressMix results: requested=25 ok=25 fail=0 elapsed_ms=250\n",
                ),
                expected[2]: async_output(
                    "stress_id", 12,
                    "IdentityStress result: requested=25 completed=25 ok=25 fail=0 "
                    "first_failure_iteration=-1 elapsed_ms=100 hz=250.000000\n",
                ),
                expected[3]: async_output(
                    "soak", 13,
                    "Soak results: seconds=2 cycles=2 ok=2 fail=0 elapsed_ms=2000\n",
                ),
            }
            for command, output in stress_outputs.items():
                status, reason = runner.classify_command(
                    command, output, False, fixture="no-sensor"
                )
                self.assertEqual("PASS", status, reason)

    def test_confirmed_reset_and_bus_frequency_stress_are_explicit_opt_ins(self) -> None:
        result = runner.make_result(runner.parse_args([
            "--dry-run", "--include-reset-stress", "--include-busfreq-stress",
            "--stress-count", "3",
        ]))
        self.assertIn("stress_reset 3 confirm", result["commands"])
        self.assertIn("stress_busfreq 3 confirm", result["commands"])

        outputs = {
            "stress_reset 3 confirm": async_output(
                "stress_reset", 60,
                "ResetStress result: requested=3 completed=3 ok=3 fail=0 "
                "first_failure_iteration=-1 elapsed_ms=30\n",
            ),
            "stress_busfreq 3 confirm": async_output(
                "stress_busfreq", 61,
                "BusFrequencyStress result: requested=3 completed=3 ok=3 fail=0 "
                "initial_hz=400000 active_hz=400000 restored_hz=400000 "
                "restore_code=0 first_failure_iteration=-1 elapsed_ms=90\n",
            ),
        }
        for command, output in outputs.items():
            with self.subTest(command=command):
                status, reason = runner.classify_command(command, output, False)
                self.assertEqual("PASS", status, reason)

    def test_samplerate_runs_on_sensor_for_both_profiles_and_is_gated_without_sensor(self) -> None:
        for profile in ("arduino", "idf"):
            sensor = runner.make_result(runner.parse_args([
                "--profile", profile, "--dry-run", "--sample-rate-count", "50"
            ]))
            self.assertIn("samplerate 0 50", sensor["commands"])
            sample_index = sensor["commands"].index("samplerate 0 50")
            self.assertEqual("wake", sensor["commands"][sample_index - 1])
            self.assertEqual("drv", sensor["commands"][sample_index + 1])
            no_sensor = runner.make_result(runner.parse_args([
                "--profile", profile, "--fixture", "no-sensor", "--dry-run",
                "--sample-rate-count", "50",
            ]))
            self.assertNotIn("samplerate 0 50", no_sensor["commands"])
            self.assertIn("sample_rate_benchmark", {
                item["name"] for item in no_sensor["skipped_optional_tests"]
            })

    def test_stress_and_samplerate_summaries_parse_counts(self) -> None:
        stress_args = runner.parse_args(["--include-stress", "--stress-count", "10"])
        stress = runner.summarize_stress(stress_args, [{
            "command": "stress 10 0x01", "status": "PASS", "elapsed_s": 0.5,
            "output": "Stress result: requested=10 ok=10 fail=0 "
                      "elapsed_ms=500 hz=20.000\n",
        }])
        self.assertEqual("PASS", stress["status"])
        self.assertEqual(10, stress["success_count"])

        sample_args = runner.parse_args(["--sample-rate-count", "50"])
        sample = runner.summarize_sample_rate(sample_args, [{
            "command": "samplerate 0 50", "status": "PASS", "elapsed_s": 1.25,
            "output": "SampleRate result: requested=50 ok=50 fail=0 "
                      "elapsed_ms=1250 hz=40.000\n",
        }])
        self.assertEqual("PASS", sample["status"])
        self.assertEqual(40.0, sample["effective_hz"])

        mismatched_sample = runner.summarize_sample_rate(sample_args, [{
            "command": "samplerate 0 50", "status": "PASS", "elapsed_s": 1.25,
            "output": "SampleRate result: requested=49 ok=49 fail=0 "
                      "elapsed_ms=1250 hz=39.200\n",
        }])
        self.assertEqual("FAIL", mismatched_sample["status"])

    def test_sample_rate_summary_requires_confirmed_output(self) -> None:
        args = runner.parse_args(["--sample-rate-count", "2"])
        for status, output in (
            ("UNKNOWN", samplerate_output()),
            ("UNKNOWN", "Sample 1/2\nSample 2/2\n"),
            ("PASS", "Sample 1/2\nSample 2/2\n"),
        ):
            summary = runner.summarize_sample_rate(args, [{
                "command": "samplerate 0 2", "status": status,
                "elapsed_s": 1.0, "output": output,
            }])
            self.assertEqual("UNKNOWN", summary["status"])

    def test_explicit_optional_gate_failures_affect_overall_status(self) -> None:
        self.assertEqual(
            "FAIL", runner.combine_requested_gate_status("PASS", "FAIL", True)
        )
        self.assertEqual(
            "UNKNOWN",
            runner.combine_requested_gate_status("PASS", "NOT_RUN", True),
        )
        self.assertEqual(
            "PASS", runner.combine_requested_gate_status("PASS", "FAIL", False)
        )
        self.assertEqual(
            "NOT_RUN",
            runner.combine_requested_gate_status("NOT_RUN", "NOT_RUN", True),
        )

    def test_repeat_and_dry_run_remain_bounded_not_run(self) -> None:
        args = runner.parse_args([
            "--dry-run", "--skip-default-commands", "--command", "version",
            "--command", "cfg", "--repeat-command-set", "3",
        ])
        result = runner.make_result(args)
        self.assertEqual(["version", "cfg"] * 3, result["commands"])
        self.assertEqual("NOT_RUN", result["overall_status"])
        self.assertTrue(all(item["status"] == "NOT_RUN" for item in result["command_results"]))

    def test_no_port_artifact_does_not_claim_hardware(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "result.json"
            self.assertEqual(0, runner.main(["--json-out", str(path), "--quiet"]))
            result = json.loads(path.read_text(encoding="utf-8"))
            self.assertEqual("NOT_RUN", result["overall_status"])
            self.assertFalse(result["hardware_attached"])
            self.assertEqual("no_hardware_audit", result["evidence_type"])


class FakeSerialBase:
    def __init__(self, *_args, **_kwargs) -> None:
        self.buffer = bytearray(b"> ")
        self.pending = bytearray()
        self.dtr = False
        self.rts = False

    def __enter__(self):
        return self

    def __exit__(self, *_args):
        return False

    @property
    def in_waiting(self) -> int:
        if not self.buffer and self.pending:
            self.buffer.extend(self.pending)
            self.pending.clear()
        return len(self.buffer)

    def read(self, length: int) -> bytes:
        data = bytes(self.buffer[:length])
        del self.buffer[:length]
        return data

    def flush(self) -> None:
        return None


class SerialExecutionAndDurabilityTests(unittest.TestCase):
    def install_serial(self, serial_class):
        previous = sys.modules.get("serial")
        sys.modules["serial"] = types.SimpleNamespace(Serial=serial_class)
        self.addCleanup(
            lambda: sys.modules.pop("serial", None)
            if previous is None else sys.modules.__setitem__("serial", previous)
        )

    def test_serial_async_waits_for_matching_result(self) -> None:
        class FakeSerial(FakeSerialBase):
            def write(self, payload: bytes) -> int:
                self.buffer.extend(b"CLI scheduled: command=init session=42\n")
                self.pending.extend(
                    b"CLI result: command=init session=42 outcome=SUCCESS "
                    b"code=0 detail=0 msg=OK\n> "
                )
                return len(payload)

        self.install_serial(FakeSerial)
        args = runner.parse_args([
            "--port", "FAKE", "--startup-delay-s", "0", "--idle-gap-s", "0.01",
        ])
        results, _, _, _, _ = runner.run_serial_commands(args, ["init"])
        self.assertEqual("PASS", results[0]["status"], results[0]["reason"])

    def test_serial_async_waits_for_prompt_split_after_terminal_result(self) -> None:
        class FakeSerial(FakeSerialBase):
            release_prompt_at = 0.0
            phase = "idle"

            @property
            def in_waiting(self) -> int:
                if not self.buffer and self.phase == "terminal":
                    self.buffer.extend(
                        b"CLI result: command=init session=42 outcome=SUCCESS "
                        b"code=0 detail=0 msg=OK\n"
                    )
                    self.phase = "prompt"
                    self.release_prompt_at = time.monotonic() + 0.03
                elif (not self.buffer and self.phase == "prompt" and
                      time.monotonic() >= self.release_prompt_at):
                    self.buffer.extend(b"> ")
                    self.phase = "done"
                return len(self.buffer)

            def write(self, payload: bytes) -> int:
                self.buffer.extend(b"CLI scheduled: command=init session=42\n")
                self.phase = "terminal"
                return len(payload)

        self.install_serial(FakeSerial)
        args = runner.parse_args([
            "--port", "FAKE", "--startup-delay-s", "0", "--idle-gap-s", "0.01",
        ])
        results, _, _, _, _ = runner.run_serial_commands(args, ["init"])
        self.assertEqual("PASS", results[0]["status"], results[0]["reason"])

    def test_soak_base_gate_rejects_incomplete_or_ambiguous_evidence(self) -> None:
        args = runner.parse_args([
            "--port", "FAKE", "--address", "0x2A", "--channel-count", "4",
            "--expected-firmware-commit", "abcdef1",
            "--operator", "test", "--board", "fake",
        ])
        commands = ["version", "cfg", "probe", "drv"]
        outputs = [
            version_output("abcdef1"),
            cfg_output(),
            probe_output(),
            drv_output(),
        ]
        results = [
            {"command": command, "status": "PASS", "output": output}
            for command, output in zip(commands, outputs)
        ]
        transcript = "\n".join(outputs)
        self.assertIsNone(
            runner.base_acceptance_failure(args, commands, results, transcript)
        )
        default_commands = runner.default_commands("arduino", "no-sensor")
        golden_outputs = base_golden_outputs()
        default_results = [
            {"command": command, "status": "PASS", "output": golden_outputs[command]}
            for command in default_commands
        ]
        self.assertIsNone(
            runner.base_acceptance_failure(
                args, default_commands, default_results,
                "\n".join(golden_outputs[command] for command in default_commands),
            )
        )

        cases = [
            ("empty", [], [], transcript, "empty"),
            ("result-count", commands, results[:-1], transcript, "one result"),
            (
                "unknown", commands,
                [results[0], {**results[1], "status": "UNKNOWN"}, results[2], results[3]],
                transcript, "was UNKNOWN",
            ),
            (
                "active-job", commands,
                [results[0], results[1], results[2],
                 {**results[3], "output": outputs[3].replace("active=0", "active=1")}],
                transcript, "APPLIED_ACTIVE",
            ),
            (
                "dirty-profile", commands,
                [results[0], results[1], results[2],
                 {**results[3], "output": outputs[3].replace(
                     "profile_dirty=0", "profile_dirty=1"
                 )}],
                transcript, "APPLIED_ACTIVE",
            ),
        ]
        for name, candidate_commands, candidate_results, candidate_transcript, reason in cases:
            with self.subTest(name=name):
                failure = runner.base_acceptance_failure(
                    args, candidate_commands, candidate_results, candidate_transcript
                )
                self.assertIsNotNone(failure)
                self.assertIn(reason, failure)

        boot_banners = (
            "=== LDC1614 Arduino Diagnostic Bring-up Example ===",
            "=== LDC161x Arduino Diagnostic Bring-up Example ===",
            "=== LDC161x Native ESP-IDF Diagnostic Bring-up Example ===",
        )
        for banner in boot_banners:
            with self.subTest(banner=banner):
                restarted = [
                    results[0], {**results[1], "output": f"{banner}\n"}, results[2], results[3]
                ]
                failure = runner.base_acceptance_failure(
                    args, commands, restarted, transcript
                )
                self.assertIsNotNone(failure)
                self.assertIn("restart banner", failure)

        expectation_cases = [
            ("address", "address", "0x2B", "address"),
            ("channels", "channel_count", 2, "channel count"),
            ("commit", "expected_firmware_commit", "abcdef2", "commit"),
            ("target", "expected_target", "esp32s3", "target"),
        ]
        for name, field, value, reason in expectation_cases:
            with self.subTest(name=name):
                original = getattr(args, field)
                setattr(args, field, value)
                try:
                    failure = runner.base_acceptance_failure(
                        args, commands, results, transcript
                    )
                finally:
                    setattr(args, field, original)
                self.assertIsNotNone(failure)
                self.assertIn(reason, failure)

        wrong_stack = transcript.replace(
            "platform=pioarduino-55.03.311", "platform=pioarduino-54.03.20"
        )
        failure = runner.base_acceptance_failure(
            args, commands, results, wrong_stack
        )
        self.assertIsNotNone(failure)
        self.assertIn("runtime stack mismatch", failure)

    def test_failed_base_matrix_prevents_soak_commands(self) -> None:
        class FakeSerial(FakeSerialBase):
            writes = []

            def write(self, payload: bytes) -> int:
                command = payload.decode().strip()
                type(self).writes.append(command)
                outputs = {
                    "version": version_output(),
                    "cfg": (
                        "CLI result: command=cfg outcome=FAILED code=14 "
                        "detail=259 msg=I2C invalid state\n> "
                    ),
                    "drv": drv_output(),
                }
                self.buffer.extend(outputs[command].encode())
                return len(payload)

        self.install_serial(FakeSerial)
        args = runner.parse_args([
            "--port", "FAKE", "--profile", "arduino", "--fixture", "no-sensor",
            "--startup-delay-s", "0", "--idle-gap-s", "0.01",
            "--include-long-soak", "--soak-duration-s", "0.1",
        ])
        results, transcript, _, _, soak = runner.run_serial_commands(
            args, ["version", "cfg", "probe", "drv"]
        )
        self.assertEqual(["version", "cfg"], FakeSerial.writes)
        self.assertEqual("FAIL", results[1]["status"])
        self.assertEqual("NOT_RUN", results[2]["status"])
        self.assertIn("cfg", results[2]["reason"])
        self.assertIn("runner fail-fast after command 2: cfg", transcript)
        self.assertIsNotNone(soak)
        self.assertFalse(soak["started"])
        self.assertEqual(0, soak["cycle_count"])

    def test_correlated_expected_failure_does_not_trigger_base_fail_fast(self) -> None:
        class FakeSerial(FakeSerialBase):
            writes = []

            def write(self, payload: bytes) -> int:
                command = payload.decode().strip()
                type(self).writes.append(command)
                outputs = {
                    "init": async_output(
                        "init", 1, "expected-nack I2C_NACK_ADDR code=15\n"
                    ).replace("outcome=SUCCESS code=0", "outcome=FAILED code=15"),
                    "cfg": cfg_output(),
                }
                self.buffer.extend(outputs[command].encode())
                return len(payload)

        self.install_serial(FakeSerial)
        args = runner.parse_args([
            "--port", "FAKE", "--startup-delay-s", "0", "--idle-gap-s", "0.01",
            "--expected-failure-token", "expected-nack",
        ])
        results, _, _, _, _ = runner.run_serial_commands(args, ["init", "cfg"])
        self.assertEqual(["init", "cfg"], FakeSerial.writes)
        self.assertEqual(["PASS", "PASS"], [result["status"] for result in results])

        malformed, _ = runner.classify_command(
            "version",
            "expected-nack I2C_NACK_ADDR code=15\n> ",
            False,
            expected_failure_patterns=runner.compile_token_patterns(["expected-nack"]),
        )
        self.assertEqual("FAIL", malformed)

    def test_expected_failure_can_be_scoped_to_one_command(self) -> None:
        class FakeSerial(FakeSerialBase):
            writes = []

            def write(self, payload: bytes) -> int:
                command = payload.decode().strip()
                type(self).writes.append(command)
                canonical = runner.canonical_command_name(command)
                failed = async_output(
                    canonical, 1, "detail=259 I2C_ERROR code=14\n"
                ).replace("outcome=SUCCESS code=0", "outcome=FAILED code=14")
                self.buffer.extend(failed.encode())
                return len(payload)

        self.install_serial(FakeSerial)
        args = runner.parse_args([
            "--port", "FAKE", "--startup-delay-s", "0", "--idle-gap-s", "0.01",
            "--expected-failure", "resetreapply confirm=detail=259",
        ])
        results, _, _, _, _ = runner.run_serial_commands(
            args, ["resetreapply confirm", "init"]
        )
        self.assertEqual(["resetreapply confirm", "init"], FakeSerial.writes)
        self.assertEqual("PASS", results[0]["status"])
        self.assertEqual("FAIL", results[1]["status"])

        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            runner.parse_args(["--expected-failure", "missing-token"])

    def test_missing_base_expectation_prevents_soak_commands(self) -> None:
        commit = runner.git_value(["rev-parse", "--short", "HEAD"])

        class FakeSerial(FakeSerialBase):
            writes = []

            def write(self, payload: bytes) -> int:
                command = payload.decode().strip()
                type(self).writes.append(command)
                outputs = {
                    "version": version_output(commit),
                    "cfg": cfg_output(),
                    "probe": probe_output(),
                    "drv": drv_output(),
                }
                self.buffer.extend(outputs[command].encode())
                return len(payload)

        self.install_serial(FakeSerial)
        args = runner.parse_args([
            "--port", "FAKE", "--profile", "arduino", "--fixture", "no-sensor",
            "--startup-delay-s", "0", "--idle-gap-s", "0.01",
            "--expected-firmware-commit", commit, "--board", "fake",
            "--include-long-soak", "--soak-duration-s", "0.1",
        ])
        _, _, _, _, soak = runner.run_serial_commands(
            args, ["version", "cfg", "probe", "drv"]
        )
        self.assertEqual(["version", "cfg", "probe", "drv"], FakeSerial.writes)
        self.assertIsNotNone(soak)
        self.assertFalse(soak["started"])
        self.assertIn("operator", soak["reason"])

    def test_exact_firmware_boot_banners_are_counted_during_soak(self) -> None:
        commit = runner.git_value(["rev-parse", "--short", "HEAD"])
        boot_banners = (
            "=== LDC1614 Arduino Diagnostic Bring-up Example ===",
            "=== LDC161x Arduino Diagnostic Bring-up Example ===",
            "=== LDC161x Native ESP-IDF Diagnostic Bring-up Example ===",
        )

        for boot_banner in boot_banners:
            with self.subTest(banner=boot_banner):
                class FakeSerial(FakeSerialBase):
                    version_writes = 0

                    def write(self, payload: bytes) -> int:
                        command = payload.decode().strip()
                        if command == "version":
                            type(self).version_writes += 1
                            output = version_output(commit)
                            if type(self).version_writes > 1:
                                output = f"{boot_banner}\n{output}"
                        else:
                            outputs = {
                                "cfg": cfg_output(),
                                "drv": drv_output(),
                                "probe": probe_output(),
                                "status": status_output(),
                                "sleep": sync_output("sleep"),
                                "wake": async_output("wake", 0),
                                "busrecover confirm": sync_output("busrecover"),
                                "state": recovery_state_output(),
                                "init": async_output("init", 50),
                            }
                            output = outputs[command]
                        self.buffer.extend(output.encode())
                        return len(payload)

                self.install_serial(FakeSerial)
                args = runner.parse_args([
                    "--port", "FAKE", "--profile", "arduino",
                    "--fixture", "no-sensor", "--startup-delay-s", "0",
                    "--idle-gap-s", "0.01", "--expected-firmware-commit", commit,
                    "--operator", "test", "--board", "fake",
                    "--include-long-soak", "--soak-duration-s", "0.01",
                ])
                _, _, _, _, soak = runner.run_serial_commands(
                    args, ["version", "cfg", "probe", "drv"]
                )
                self.assertIsNotNone(soak)
                self.assertTrue(soak["started"])
                self.assertEqual("FAIL", soak["status"])
                self.assertEqual(0, soak["cycle_count"])
                self.assertEqual(1, soak["incomplete_cycle"])
                self.assertEqual(1, soak["reset_count"])
                self.assertGreater(soak["reset_count"], 0)

    def test_mid_soak_exception_counts_no_partial_cycle(self) -> None:
        commit = runner.git_value(["rev-parse", "--short", "HEAD"])

        class FakeSerial(FakeSerialBase):
            writes = []

            def write(self, payload: bytes) -> int:
                command = payload.decode().strip()
                type(self).writes.append(command)
                if command == "status":
                    raise OSError("simulated mid-cycle disconnect")
                outputs = {
                    "version": version_output(commit),
                    "cfg": cfg_output(),
                    "probe": probe_output(),
                    "drv": drv_output(),
                }
                self.buffer.extend(outputs[command].encode())
                return len(payload)

        self.install_serial(FakeSerial)
        args = runner.parse_args([
            "--port", "FAKE", "--profile", "arduino", "--fixture", "no-sensor",
            "--startup-delay-s", "0", "--idle-gap-s", "0.01",
            "--expected-firmware-commit", commit,
            "--operator", "test", "--board", "fake",
            "--include-long-soak", "--soak-duration-s", "0.2",
            "--soak-cycle-delay-s", "0",
        ])
        with self.assertRaises(runner.SerialRunFailure) as captured:
            runner.run_serial_commands(args, ["version", "cfg", "probe", "drv"])
        soak = captured.exception.soak
        self.assertIsNotNone(soak)
        self.assertTrue(soak["started"])
        self.assertEqual(0, soak["cycle_count"])
        self.assertEqual(1, soak["incomplete_cycle"])
        self.assertEqual(
            ["version", "cfg", "probe", "drv", "version", "probe", "status"],
            FakeSerial.writes,
        )

    def test_mid_command_exception_keeps_raw_and_writes_fail_json(self) -> None:
        class FakeSerial(FakeSerialBase):
            writes = 0

            def write(self, payload: bytes) -> int:
                type(self).writes += 1
                if type(self).writes == 1:
                    self.buffer.extend(version_output().encode())
                    return len(payload)
                raise OSError("simulated mid-run disconnect")

        self.install_serial(FakeSerial)
        with tempfile.TemporaryDirectory() as temp:
            raw = Path(temp) / "raw.txt"
            result_path = Path(temp) / "result.json"
            exit_code = runner.main([
                "--port", "FAKE", "--startup-delay-s", "0", "--idle-gap-s", "0.01",
                "--skip-default-commands", "--command", "version", "--command", "cfg",
                "--raw-transcript-out", str(raw), "--json-out", str(result_path), "--quiet",
            ])
            result = json.loads(result_path.read_text(encoding="utf-8"))
            raw_bytes = raw.read_bytes()
            raw_text = raw_bytes.decode("utf-8")
        self.assertEqual(1, exit_code)
        self.assertEqual("FAIL", result["overall_status"])
        self.assertEqual("serial_failure", result["evidence_type"])
        self.assertEqual("OSError", result["serial_failure"]["type"])
        self.assertEqual("3.0.0", result["firmware_version"])
        self.assertNotIn("transcript", result)
        self.assertEqual(raw.name, result["raw_transcript"]["file"])
        self.assertEqual(len(raw_bytes), result["raw_transcript"]["bytes"])
        self.assertEqual(
            hashlib.sha256(raw_bytes).hexdigest(),
            result["raw_transcript"]["sha256"],
        )
        self.assertIn("### command 1: version", raw_text)
        self.assertIn("simulated mid-run disconnect", raw_text)

    def test_disconnect_keeps_partial_startup_command_and_soak_responses(self) -> None:
        for stage in ("startup", "command", "soak"):
            for failure_point in ("in_waiting", "read"):
                with self.subTest(stage=stage, failure_point=failure_point):
                    partial = f"partial {stage} response before disconnect\n"

                    class DisconnectSerial(FakeSerialBase):
                        def __init__(self, *args, **kwargs):
                            super().__init__(*args, **kwargs)
                            self.disconnect = stage == "startup"
                            self.version_count = 0
                            if self.disconnect:
                                self.buffer = bytearray(partial.encode())

                        @property
                        def in_waiting(self) -> int:
                            if self.disconnect and not self.buffer:
                                if failure_point == "in_waiting":
                                    raise OSError("simulated response disconnect")
                                return 1
                            return len(self.buffer)

                        def read(self, length: int) -> bytes:
                            if self.disconnect and not self.buffer:
                                raise OSError("simulated response disconnect")
                            return super().read(length)

                        def write(self, payload: bytes) -> int:
                            command = payload.decode().strip()
                            self.version_count += command == "version"
                            self.disconnect = stage == "command" or self.version_count == 2
                            output = partial if self.disconnect else {
                                "version": version_output(), "cfg": cfg_output(),
                                "probe": probe_output(), "drv": drv_output(),
                                "wake": async_output("wake", 0),
                            }[command]
                            self.buffer.extend(output.encode())
                            return len(payload)

                    self.install_serial(DisconnectSerial)
                    arguments = [
                        "--port", "FAKE", "--startup-delay-s", "0", "--idle-gap-s", "0.01",
                        "--skip-default-commands", "--command", "version", "--command", "cfg",
                        "--command", "probe", "--command", "drv", "--quiet",
                        "--expected-firmware-commit", "abcdef1", "--operator", "test", "--board", "fake",
                    ]
                    if stage == "soak":
                        arguments.extend([
                            "--fixture", "no-sensor", "--include-long-soak", "--soak-duration-s", "1",
                            "--allow-reduced-soak-gate",
                        ])
                    with tempfile.TemporaryDirectory() as temp:
                        raw = Path(temp) / "raw.txt"
                        result = runner.make_result(runner.parse_args(
                            [*arguments, "--raw-transcript-out", str(raw)]
                        ))
                        raw_text = raw.read_text(encoding="utf-8")
                    self.assertEqual("FAIL", result["overall_status"])
                    self.assertEqual("OSError", result["serial_failure"]["type"])
                    self.assertTrue(result["hardware_attached"])
                    self.assertIn(partial, raw_text)
                    self.assertIn(partial, result["transcript"])
                    self.assertEqual(1, raw_text.count(partial))
                    if stage == "soak":
                        self.assertTrue(result["soak"]["started"])
                        self.assertEqual(0, result["soak"]["cycle_count"])
                        self.assertEqual(1, result["soak"]["incomplete_cycle"])

    def test_async_continuation_disconnect_keeps_both_response_parts(self) -> None:
        class DisconnectSerial(FakeSerialBase):
            release_at = None
            disconnect = False

            @property
            def in_waiting(self) -> int:
                if not self.buffer:
                    if self.disconnect:
                        raise OSError("simulated continuation disconnect")
                    if self.release_at is not None and time.monotonic() >= self.release_at:
                        self.buffer.extend(b"partial asynchronous result\n")
                        self.disconnect = True
                return len(self.buffer)

            def write(self, payload: bytes) -> int:
                self.buffer.extend(b"CLI scheduled: command=init session=42\n")
                self.release_at = time.monotonic() + 0.03
                return len(payload)

        self.install_serial(DisconnectSerial)
        result = runner.make_result(runner.parse_args([
            "--port", "FAKE", "--startup-delay-s", "0", "--idle-gap-s", "0.01",
            "--skip-default-commands", "--command", "init",
        ]))
        self.assertEqual("FAIL", result["overall_status"])
        self.assertIn("CLI scheduled: command=init session=42\npartial asynchronous result\n",
                      result["transcript"])
        self.assertEqual("OSError", result["serial_failure"]["type"])

    def test_interrupted_receive_preserves_partial_bytes_and_reraises(self) -> None:
        partial = "partial target output before Ctrl+C\n"
        for failure_point in ("in_waiting", "read", "sleep"):
            with self.subTest(failure_point=failure_point):
                class InterruptedSerial(FakeSerialBase):
                    def __init__(self, *args, **kwargs):
                        super().__init__(*args, **kwargs)
                        self.buffer = bytearray(partial.encode())

                    @property
                    def in_waiting(self) -> int:
                        if not self.buffer:
                            if failure_point == "in_waiting":
                                raise KeyboardInterrupt("simulated Ctrl+C")
                            return 1 if failure_point == "read" else 0
                        return len(self.buffer)

                    def read(self, length: int) -> bytes:
                        if not self.buffer:
                            raise KeyboardInterrupt("simulated Ctrl+C")
                        return super().read(length)

                real_sleep = time.sleep

                def interrupted_sleep(duration: float) -> None:
                    # runner.time is the global time module, so stdlib code sees
                    # this patch too: on POSIX, subprocess.Popen.wait(timeout)
                    # polls with time.sleep, and make_result runs git through
                    # subprocess. Interrupt only the runner's own waits.
                    if sys._getframe(1).f_globals.get("__name__") != runner.__name__:
                        real_sleep(duration)
                        return
                    if duration > 0:
                        raise KeyboardInterrupt("simulated Ctrl+C")

                captured = []
                with patch.object(runner.time, "sleep", new=interrupted_sleep):
                    with self.assertRaises(KeyboardInterrupt):
                        runner.read_available(
                            InterruptedSerial(), time.monotonic() + 1, 1, [r">\s*$"],
                            on_error=captured.append,
                        )
                    self.install_serial(InterruptedSerial)
                    result = runner.make_result(runner.parse_args([
                        "--port", "FAKE", "--startup-delay-s", "0", "--skip-default-commands",
                    ]))
                self.assertEqual([partial], captured)
                self.assertEqual("FAIL", result["overall_status"])
                self.assertEqual("KeyboardInterrupt", result["serial_failure"]["type"])
                self.assertTrue(result["hardware_attached"])
                self.assertIn(partial, result["transcript"])

    def test_async_response_capture_limit_covers_both_reads(self) -> None:
        scheduled = b"CLI scheduled: command=init session=42\n"
        terminal = (b"CLI result: command=init session=42 outcome=SUCCESS "
                    b"code=0 detail=0 msg=OK\n> ")

        class SplitSerial(FakeSerialBase):
            release_at = None

            @property
            def in_waiting(self) -> int:
                if (not self.buffer and self.release_at is not None and
                        time.monotonic() >= self.release_at):
                    self.buffer.extend(terminal)
                    self.release_at = None
                return len(self.buffer)

            def write(self, payload: bytes) -> int:
                self.buffer.extend(scheduled)
                self.release_at = time.monotonic() + 0.03
                return len(payload)

        self.install_serial(SplitSerial)
        with patch.object(runner, "MAX_RESPONSE_BYTES", len(terminal)):
            results, transcript, _, _, _ = runner.run_serial_commands(runner.parse_args([
                "--port", "FAKE", "--startup-delay-s", "0", "--idle-gap-s", "0.01",
            ]), ["init"])
        self.assertEqual("FAIL", results[0]["status"])
        self.assertTrue(results[0]["timed_out"])
        self.assertIn(runner.RESPONSE_LIMIT_MARKER, transcript)

    def test_read_waits_past_usage_text_that_ends_in_angle_bracket(self) -> None:
        # Bench 2026-12-08: a USB read ended right after "<value>\n" or
        # "<count> " in usage/help text; the old loose prompt match stopped
        # there and the command failed although its prompt followed.
        for first, rest in (
            (b"\x1b[31m[E]\x1b[0m usage: settle <ch> <value>\n", b"> "),
            (b"  stress_busfreq <count> ", b"confirm - Stress bus frequency\n> "),
            (b"usage: decode status <raw16>\ndecode data <msb> <lsb>", b"\n> "),
        ):
            with self.subTest(first=first):
                class SplitSerial(FakeSerialBase):
                    def __init__(self, *args, **kwargs) -> None:
                        super().__init__(*args, **kwargs)
                        self.buffer = bytearray(first)
                        self.release_at = time.monotonic() + 0.05

                    @property
                    def in_waiting(self) -> int:
                        if (not self.buffer and self.release_at is not None and
                                time.monotonic() >= self.release_at):
                            self.buffer.extend(rest)
                            self.release_at = None
                        return len(self.buffer)

                output, timed_out = runner.read_available(
                    SplitSerial(), time.monotonic() + 2.0, 0.5,
                    [runner.PROMPT_BOUNDARY_PATTERN.pattern],
                )
                self.assertFalse(timed_out)
                self.assertEqual((first + rest).decode(), output)
                self.assertIsNotNone(
                    runner.PROMPT_BOUNDARY_PATTERN.search(runner.strip_ansi(output)))

    def test_serial_commands_stop_reading_only_at_a_prompt_line(self) -> None:
        seen = []
        real_read = runner.read_available

        def recording_read(ser, deadline, idle_gap_s, prompt_patterns, *args, **kwargs):
            seen.append(list(prompt_patterns))
            return real_read(ser, deadline, idle_gap_s, prompt_patterns, *args, **kwargs)

        self.install_serial(FakeSerialBase)
        with patch.object(runner, "read_available", new=recording_read):
            runner.run_serial_commands(runner.parse_args([
                "--port", "FAKE", "--startup-delay-s", "0", "--idle-gap-s", "0.01",
            ]), [])
        self.assertTrue(seen)
        for patterns in seen:
            self.assertEqual([runner.PROMPT_BOUNDARY_PATTERN.pattern], patterns)

    def test_disconnect_before_received_bytes_does_not_claim_hardware_evidence(self) -> None:
        class DisconnectSerial(FakeSerialBase):
            @property
            def in_waiting(self) -> int:
                raise OSError("simulated disconnect before any received bytes")

        self.install_serial(DisconnectSerial)
        result = runner.make_result(runner.parse_args([
            "--port", "FAKE", "--startup-delay-s", "0", "--skip-default-commands",
        ]))
        self.assertEqual("FAIL", result["overall_status"])
        self.assertEqual("serial_failure", result["evidence_type"])
        self.assertFalse(result["hardware_attached"])
        self.assertEqual("", runner.transcript_payload(result["transcript"]))
        self.assertIn("simulated disconnect before any received bytes", result["transcript"])

    def test_serial_context_exit_after_soak_keeps_complete_evidence_and_fails(self) -> None:
        commit = runner.git_value(["rev-parse", "--short", "HEAD"])

        class CloseFailSerial(FakeSerialBase):
            def __exit__(self, *_args):
                raise OSError("simulated close failure after soak")

            def write(self, payload: bytes) -> int:
                command = payload.decode().strip()
                outputs = {
                    "version": version_output(commit),
                    "cfg": cfg_output(),
                    "probe": probe_output(),
                    "status": status_output(),
                    "sleep": sync_output("sleep"),
                    "wake": async_output("wake", 0),
                    "busrecover confirm": sync_output("busrecover"),
                    "state": recovery_state_output(),
                    "init": async_output("init", 51),
                    "drv": drv_output(),
                }
                self.buffer.extend(outputs[command].encode())
                return len(payload)

        self.install_serial(CloseFailSerial)
        with tempfile.TemporaryDirectory() as temp:
            raw = Path(temp) / "raw.txt"
            result_path = Path(temp) / "result.json"
            exit_code = runner.main([
                "--port", "FAKE", "--profile", "arduino", "--fixture", "no-sensor",
                "--startup-delay-s", "0", "--idle-gap-s", "0.01",
                "--skip-default-commands", "--command", "version", "--command", "cfg",
                "--command", "probe", "--command", "drv",
                "--allow-reduced-soak-gate",
                "--expected-firmware-commit", commit, "--operator", "test", "--board", "fake",
                "--include-long-soak", "--soak-duration-s", "0.02",
                "--soak-cycle-delay-s", "0", "--raw-transcript-out", str(raw),
                "--json-out", str(result_path), "--quiet",
            ])
            result = json.loads(result_path.read_text(encoding="utf-8"))
            raw_text = raw.read_text(encoding="utf-8")
        self.assertEqual(1, exit_code)
        self.assertEqual("FAIL", result["overall_status"])
        self.assertEqual("serial_failure", result["evidence_type"])
        self.assertEqual("PASS", result["soak"]["status"])
        self.assertEqual(["wake", "drv"], result["commands"][-2:])
        self.assertGreaterEqual(result["soak"]["cycle_count"], 1)
        self.assertEqual(
            result["soak"]["cycle_count"] * len(runner.NO_SENSOR_SOAK_COMMANDS),
            result["soak"]["command_count"],
        )
        for command in set(runner.NO_SENSOR_SOAK_COMMANDS):
            self.assertEqual(
                (result["soak"]["cycle_count"] *
                 runner.NO_SENSOR_SOAK_COMMANDS.count(command)),
                result["soak"]["command_counts"][command]["PASS"],
            )
        self.assertIn("### soak cycle", raw_text)
        self.assertIn("simulated close failure after soak", raw_text)

    def test_serial_open_failure_is_explicit_fail_not_not_run(self) -> None:
        class OpenFailSerial:
            def __init__(self, *_args, **_kwargs):
                raise OSError("could not open port")

        self.install_serial(OpenFailSerial)
        args = runner.parse_args(["--port", "FAKE"])
        result = runner.make_result(args)
        self.assertEqual("FAIL", result["overall_status"])
        self.assertFalse(result["hardware_attached"])
        self.assertEqual("serial_failure", result["evidence_type"])
        self.assertEqual("OSError", result["serial_failure"]["type"])


class SensorEvidenceAndMatrixTests(unittest.TestCase):
    def test_read_requires_complete_consistent_physical_evidence(self) -> None:
        good = base_golden_outputs()["read 0x01"]
        self.assertEqual("PASS", runner.classify_command("read 1", good, False)[0])
        mutations = (
            good[:good.index("sample channel=")] + "CLI result: command=read session=0 outcome=SUCCESS code=0\n> ",
            good.replace("selected=0x01", "selected=0x02"),
            good.replace("valid=0x01", "valid=0x03"),
            good.replace("raw28=0x0010002", "raw28=0x0010003"),
            good.replace("msb=0x0001", "msb=0x8001"),
            good.replace("quality=0x0001", "quality=0x0002"),
            good.replace("status_before=0x0048 observed=1 raw=0x0048", "status_before=0x0040 observed=1 raw=0x0040"),
            good.replace("status_before=0x0048 observed=1 raw=0x0048", "status_before=0x2848 observed=1 raw=0x2848"),
            good.replace("status_after=0x0000 observed=1 raw=0x0000", "status_after=0x0008 observed=1 raw=0x0008"),
            good.replace("msb=0x0001 lsb=0x0002 raw=0x0010002 raw28=0x0010002", "msb=0x0000 lsb=0x0000 raw=0x0000000 raw28=0x0000000"),
            good.replace("bounds=PASS", "bounds=OUT_OF_RANGE"),
            good.replace("frequency_hz=1000.0", "frequency_hz=1..0"),
            good.replace("frequency_hz=1000.0", "frequency_hz=0.0"),
            good.replace("frequency_hz=1000.0", "frequency_hz=10000001.0"),
            good.replace("drdy=1 unread=0x01", "drdy=0 unread=0x00"),
            good.replace("drdy=1 unread=0x01 err_ch=255 ur=0 or=0 wd=0 ah=0 al=0 zc=0", ""),
        )
        for index, candidate in enumerate(mutations):
            with self.subTest(index=index):
                self.assertEqual("FAIL", runner.classify_command("read 1", candidate, False)[0])

    def test_read_accepts_newer_conversion_pending_after_coherent_read(self) -> None:
        # STATUS-after shows UNREADCONV0 again. This says nothing about
        # how many conversions occurred or whether any were lost.
        good = base_golden_outputs()["read 0x01"]
        pending = good.replace("newer_pending=0x00", "newer_pending=0x01").replace(
            "status_after=0x0000 observed=1 raw=0x0000 drdy=0 unread=0x00",
            "status_after=0x0008 observed=1 raw=0x0008 drdy=0 unread=0x01").replace(
            "quality=0x0001 quality_names=FRESH",
            "quality=0x0081 quality_names=FRESH|NEWER_CONVERSION_PENDING")
        self.assertEqual("PASS", runner.classify_command("read 1", pending, False)[0])
        self.assertEqual("FAIL", runner.classify_command(
            "read 1", pending.replace("quality=0x0081", "quality=0x0080"), False)[0])
        self.assertEqual("FAIL", runner.classify_command(
            "read 1", pending.replace("newer_pending=0x01", "newer_pending=0x00"), False)[0])
        # Firmware that still prints the retired key and quality name is rejected.
        retired = pending.replace("newer_pending=", "overrun=").replace(
            "NEWER_CONVERSION_PENDING", "DATA_LOST")
        self.assertEqual("FAIL", runner.classify_command("read 1", retired, False)[0])

    def test_session_newer_pending_count_is_not_a_sensor_fault(self) -> None:
        summary = ("session_channel=0 selected=10 valid=3 fresh=3 error=0 newer_pending=1 "
                   "bounds_fail=0 min_hz=3313715.99 max_hz=3313729.04")
        self.assertFalse(any(p.search(summary) for p in runner.SENSOR_CONDITION_PATTERNS))
        for fault in (summary.replace("error=0", "error=1"),
                      summary.replace("bounds_fail=0", "bounds_fail=2")):
            self.assertTrue(any(p.search(fault) for p in runner.SENSOR_CONDITION_PATTERNS))

    def test_no_sensor_acceptance_preserves_fault_evidence_without_sensor_pass(self) -> None:
        faulted = base_golden_outputs()["read 0x01"].replace("valid=0x01", "valid=0x00")
        faulted = faulted.replace("error=0x00", "error=0x01").replace("msb=0x0001", "msb=0x8001")
        faulted = faulted.replace("quality=0x0001 quality_names=FRESH", "quality=0x0005 quality_names=FRESH|UNDER_RANGE")
        faulted = faulted.replace("bounds=PASS", "bounds=OUT_OF_RANGE")
        self.assertEqual("PASS", runner.classify_command("read 1", faulted, False, fixture="no-sensor")[0])
        self.assertEqual("FAIL", runner.classify_command("read 1", faulted, False)[0])

    def test_samplerate_rejects_missing_duplicate_and_faulted_sample_rows(self) -> None:
        good = samplerate_output()
        sample = next(line for line in good.splitlines() if line.startswith("samplerate_sample=0"))
        for candidate in (good.replace(sample + "\n", ""), good.replace("samplerate_sample=1", "samplerate_sample=0"),
                          good.replace("valid=1", "valid=0"), good.replace("frequency_hz=1000000.000000", "frequency_hz=0.0"),
                          good.replace(sample, sample + "\n" + sample.replace("valid=1", "valid=0"))):
            self.assertEqual("FAIL", runner.classify_command("samplerate 0 2", candidate, False)[0])

    def test_samplerate_accepts_reported_newer_pending_on_coherent_sample(self) -> None:
        # newer_pending reports unread data again at STATUS-after. It cannot
        # date a conversion relative to the LSB read.
        pending = samplerate_output().replace("newer_pending=0", "newer_pending=1")
        self.assertEqual("PASS", runner.classify_command("samplerate 0 2", pending, False)[0])
        for candidate in (pending.replace("error=0", "error=1"), pending.replace("fresh=1", "fresh=0"),
                          pending.replace("within_bounds=1", "within_bounds=0"),
                          pending.replace("newer_pending=", "overrun=")):
            self.assertEqual("FAIL", runner.classify_command("samplerate 0 2", candidate, False)[0])

    def test_samplerate_readiness_correlates_each_sample_to_selected_unread(self) -> None:
        good = samplerate_output()
        first_ready = next(line for line in good.splitlines() if line.startswith("samplerate_ready sample=0"))
        no_ready = "\n".join(line for line in good.splitlines() if not line.startswith("samplerate_ready"))
        candidates = (
            no_ready,
            good.replace("status_snapshot=1", "status_snapshot=0"),
            good.replace("status_raw=0x0048", "status_raw=0x0044"),
            good.replace("check=1", "check=2"),
            good.replace("ready=1", "ready=0"),
            good.replace("ready_status_raw=0x0048", "ready_status_raw=0x0040"),
            good.replace("sample=0 check=1", "sample=1 check=1"),
            good.replace("samplerate_sample=0", first_ready + "\nsamplerate_sample=0"),
            good.replace("0x0048", "0x2848"),
        )
        for index, candidate in enumerate(candidates):
            with self.subTest(index=index):
                self.assertEqual("FAIL", runner.classify_command("samplerate 0 2", candidate, False)[0])

        # Global DRDY can be clear mid-scan while the selected channel is fresh.
        partial_scan = good.replace("0x0048", "0x0008")
        self.assertEqual("PASS", runner.classify_command("samplerate 0 2", partial_scan, False)[0])
        channel_one = samplerate_output(channel=1).replace("0x0044", "0x0004")
        self.assertEqual("PASS", runner.classify_command("samplerate 1 2", channel_one, False)[0])
        self.assertEqual("FAIL", runner.classify_command("samplerate 0 2", channel_one, False)[0])

        retry = good.replace(first_ready, first_ready.replace("ready=1", "ready=0").replace("0x0048", "0x0000") +
                             "\n" + first_ready.replace("check=1", "check=2")).replace("ready_checks=2", "ready_checks=3")
        self.assertEqual("PASS", runner.classify_command("samplerate 0 2", retry, False)[0])
        self.assertEqual("FAIL", runner.classify_command("samplerate 0 2", retry.replace("status_raw=0x0000", "status_raw=0xA000"), False)[0])
        extending_retry = retry.replace("check=2 ready=1 status_snapshot=1 status_raw=0x0048 code=0 deadline_ms=10000",
                                         "check=2 ready=1 status_snapshot=1 status_raw=0x0048 code=0 deadline_ms=10001")
        self.assertEqual("FAIL", runner.classify_command("samplerate 0 2", extending_retry, False)[0])

    def test_custom_gate_requires_probe_and_consistent_firmware(self) -> None:
        args = runner.parse_args(["--expected-firmware-commit", "abcdef1"])
        transcript = version_output() + cfg_output() + probe_output()
        results = []
        runner.append_expectation_results(args, results, transcript)
        self.assertIn("expect-chip-identity", [item["command"] for item in results])
        for extra in (version_output("abcdef2"), version_output().replace("firmware_status=clean", "firmware_status=dirty"),
                      version_output().replace("target=esp32s2", "target=esp32s3")):
            results = [{"command": "probe", "status": "PASS", "output": probe_output()}]
            runner.append_expectation_results(args, results, transcript + extra)
            self.assertIn("expect-consistent-firmware", [item["command"] for item in results])
        duplicate = probe_output().replace("match=YES code=0\n", "match=YES code=0\nmanufacturer_id=0x0000 device_id=0x3055 match=YES code=0\n")
        self.assertEqual("FAIL", runner.classify_command("probe", duplicate, False)[0])
        for extra in (cfg_output().replace("address=0x2A", "address=0x2B"),
                      cfg_output().replace("variant_channels=4", "variant_channels=2")):
            results = [{"command": "probe", "status": "PASS", "output": probe_output()}]
            runner.append_expectation_results(args, results, transcript + extra)
            self.assertIn("expect-consistent-binding", [item["command"] for item in results])

    def test_partial_command_matrix_never_passes(self) -> None:
        self.assertEqual("UNKNOWN", runner.overall_status(
            [{"status": "PASS"}, {"status": "NOT_RUN"}], None, version_output()))

    def test_live_modes_cover_only_variant_channels_and_restore_compiled_profile(self) -> None:
        for count in (2, 4):
            for fixture in ("default", "no-sensor"):
                commands = runner.mode_matrix_commands(count, fixture, 3)
                modes = [command for command in commands if command.startswith("mode ")]
                self.assertEqual([f"mode single {channel}" for channel in range(count)] +
                                 [f"mode seq {size}" for size in range(2, count + 1)], modes)
                self.assertEqual("drv", commands[-1])
                self.assertEqual(count * 2, commands.count("profile reset"))
                self.assertIn("profile commit confirm", commands)
                self.assertEqual(fixture != "no-sensor", any(command.startswith("samplerate ") for command in commands))
                self.assertEqual(fixture == "no-sensor", any(command.startswith("read ") for command in commands))
                for command in commands:
                    if command.startswith("samplerate "):
                        self.assertLess(int(command.split()[1]), count)

    def test_dry_run_modes_and_soak_expose_scope_without_hardware_claim(self) -> None:
        for profile in ("arduino", "idf"):
            for fixture in ("default", "no-sensor"):
                args = runner.parse_args(["--dry-run", "--profile", profile, "--fixture", fixture,
                                          "--include-mode-matrix", "--include-long-soak", "--soak-duration-s", "1"])
                result = runner.make_result(args)
                self.assertEqual("NOT_RUN", result["overall_status"])
                self.assertFalse(result["hardware_attached"])
                self.assertEqual(runner.soak_commands(args), result["soak"]["commands_per_cycle"])


class SensorSoakAndCaptureBoundsTests(unittest.TestCase):
    install_serial = SerialExecutionAndDurabilityTests.install_serial
    def test_sensor_soak_runs_on_both_frameworks_and_stops_on_bad_sample(self) -> None:
        for profile in ("arduino", "idf"):
            for fault in (False, True):
                with self.subTest(profile=profile, fault=fault):
                    class FakeSerial(FakeSerialBase):
                        writes = []

                        def write(self, payload: bytes) -> int:
                            command = payload.decode().strip()
                            type(self).writes.append(command)
                            outputs = base_golden_outputs()
                            outputs["samplerate 0 2"] = samplerate_output().replace("valid=1", "valid=0") if fault else samplerate_output()
                            output = outputs[command]
                            if profile == "idf":
                                output = output.replace("platform=pioarduino-55.03.311", "platform=esp-idf-native").replace("framework=arduino", "framework=esp-idf")
                            self.buffer.extend(output.encode())
                            return len(payload)

                    self.install_serial(FakeSerial)
                    args = runner.parse_args(["--port", "FAKE", "--startup-delay-s", "0", "--profile", profile,
                                              "--expected-idf-version", "5.5.5", "--expected-firmware-commit", "abcdef1",
                                              "--operator", "test", "--board", "fake", "--include-long-soak",
                                              "--soak-duration-s", "0.001", "--soak-sample-count", "2"])
                    _, _, _, _, soak = runner.run_serial_commands(args, ["version", "cfg", "probe", "drv"])
                    self.assertTrue(soak["started"])
                    self.assertEqual("FAIL" if fault else "PASS", soak["status"])
                    if fault:
                        self.assertEqual(0, soak["cycle_count"])
                        self.assertEqual(1, soak["incomplete_cycle"])
                        self.assertEqual("samplerate 0 2", FakeSerial.writes[-1])

    def test_command_capture_limit_preserves_partial_evidence(self) -> None:
        class FakeSerial(FakeSerialBase):
            def write(self, payload: bytes) -> int:
                self.buffer.extend(b"noise " * 100)
                return len(payload)
        self.install_serial(FakeSerial)
        args = runner.parse_args(["--port", "FAKE", "--startup-delay-s", "0"])
        with patch.object(runner, "MAX_RESPONSE_BYTES", 100):
            results, transcript, _, _, _ = runner.run_serial_commands(args, ["version", "probe"])
        self.assertEqual("FAIL", results[0]["status"])
        self.assertEqual("NOT_RUN", results[1]["status"])
        self.assertIn(runner.RESPONSE_LIMIT_MARKER, transcript)
        self.assertLess(len(results[0]["output"]), 200)

    def test_session_capture_limit_is_explicit_and_retains_raw_prefix(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "capture.txt"
            journal = runner.TranscriptJournal(str(path))
            journal.open()
            try:
                with patch.object(runner, "MAX_TRANSCRIPT_BYTES", 512):
                    journal.append("captured identity\n")
                    with self.assertRaisesRegex(RuntimeError, "capture limit"):
                        journal.append("x" * 600)
                    journal.append("must not append after cap")
                raw = path.read_text()
                self.assertIn("captured identity", raw)
                self.assertIn("incomplete transcript; FAIL", raw)
                self.assertNotIn("must not append", raw)
                self.assertLessEqual(len(raw.encode()), 512)
            finally:
                journal.close()

    def test_raw_transcript_limit_fits_maximum_soak_at_measured_rate(self) -> None:
        # Measured 2026-12-05 on ESP32-S3 with an LDC1612, sensor soak with
        # --soak-sample-count 10 --soak-cycle-delay-s 1: the former 128 MiB
        # limit filled in 4 h 04 min.
        measured_bytes_per_s = 128 * 1024 * 1024 / (4 * 3600 + 4 * 60)
        self.assertGreaterEqual(
            runner.MAX_TRANSCRIPT_BYTES,
            2 * runner.MAX_SOAK_DURATION_S * measured_bytes_per_s,
        )
        self.assertEqual(runner.MAX_TRANSCRIPT_BYTES,
                         runner.TranscriptJournal("raw.txt").limit_bytes())
        # Without a raw file the whole transcript is in memory, so the old
        # in-memory bound remains the capture limit.
        self.assertEqual(runner.MAX_TRANSCRIPT_MEMORY_BYTES,
                         runner.TranscriptJournal("").limit_bytes())
        self.assertLess(
            runner.MAX_TRANSCRIPT_MEMORY_BYTES + runner.MAX_TRANSCRIPT_EVIDENCE_BYTES,
            runner.MAX_TRANSCRIPT_BYTES,
        )

    def test_journal_memory_stays_bounded_while_raw_file_grows(self) -> None:
        memory_limit = 4096
        evidence_limit = 1024

        def memory_bytes(journal) -> int:
            return sum(len(part.encode("utf-8")) + 1 for part in journal.parts)

        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "capture.txt"
            journal = runner.TranscriptJournal(str(path))
            journal.open()
            try:
                with patch.object(runner, "MAX_TRANSCRIPT_MEMORY_BYTES", memory_limit), \
                        patch.object(runner, "MAX_TRANSCRIPT_EVIDENCE_BYTES", evidence_limit):
                    journal.append("### command 1: version\n" + version_output())
                    for cycle in range(1, 121):
                        journal.append(f"### soak cycle {cycle} command 1: version\n"
                                       + version_output())
                        journal.append(f"### soak cycle {cycle} command 2: samplerate 0 2\n"
                                       + samplerate_output())
                    self.assertFalse(journal.mirror_complete)
                    bound = memory_limit + evidence_limit + len(runner.TRANSCRIPT_MIRROR_NOTICE) + 1
                    self.assertLessEqual(memory_bytes(journal), bound)
                    self.assertGreater(path.stat().st_size, 20 * bound)

                    # Distinct identity lines after the mirror stay visible to
                    # the run-wide consistency check.
                    args = runner.parse_args(["--expected-firmware-commit", "abcdef1"])
                    probe = [{"command": "probe", "status": "PASS", "output": probe_output()}]
                    runner.append_expectation_results(args, probe, journal.text())
                    self.assertNotIn("expect-consistent-firmware",
                                     [item["command"] for item in probe])
                    journal.append("### soak cycle 121 command 1: version\n"
                                   + version_output("abcdef2"))
                    probe = [{"command": "probe", "status": "PASS", "output": probe_output()}]
                    runner.append_expectation_results(args, probe, journal.text())
                    self.assertIn("expect-consistent-firmware",
                                  [item["command"] for item in probe])
                    text = journal.text()
                    self.assertEqual(1, text.count(runner.TRANSCRIPT_MIRROR_NOTICE))
                    self.assertEqual(1, text.count("firmware_git=abcdef2"))
                    self.assertNotIn("### soak cycle 120 ", text)

                    # Distinct identity lines are bounded too; overflow fails
                    # explicitly instead of dropping evidence silently.
                    with self.assertRaisesRegex(RuntimeError, "identity evidence limit"):
                        for index in range(100):
                            journal.append(version_output(f"{index:07x}"))
                    journal.append("### soak cycle 122 command 1: version\n"
                                   + version_output("abcdef3"))
                    self.assertLessEqual(
                        memory_bytes(journal),
                        bound + len(runner.TRANSCRIPT_EVIDENCE_LIMIT_MARKER) + 1,
                    )
                raw = path.read_text(encoding="utf-8")
                self.assertEqual(120, raw.count("command 2: samplerate 0 2"))
                self.assertIn("firmware_git=abcdef3", raw)
            finally:
                journal.close()

    def test_markdown_references_oversize_transcript_instead_of_embedding(self) -> None:
        result = runner.make_result(runner.parse_args(["--dry-run"]))
        result["transcript"] = "### startup\nsmall target output\n"
        self.assertIn("small target output", runner.render_markdown(result))

        result["transcript"] = "x" * (runner.MAX_MARKDOWN_TRANSCRIPT_BYTES + 1)
        markdown = runner.render_markdown(result)
        self.assertNotIn("x" * 1000, markdown)
        self.assertIn("Transcript not embedded", markdown)
        self.assertIn("JSON `transcript` field", markdown)
        self.assertLess(len(markdown), 64 * 1024)

        result["transcript"] = "### startup\nsmall target output\n"
        result["transcript_capture"]["memory_complete"] = False
        result["raw_transcript"] = {"file": "raw.txt", "bytes": 3, "sha256": "0" * 64}
        markdown = runner.render_markdown(result)
        self.assertNotIn("small target output", markdown)
        self.assertIn("only partly held in memory", markdown)
        self.assertIn("Raw transcript file: `raw.txt`", markdown)

    def test_capture_limit_during_soak_reports_what_ran(self) -> None:
        class NoSensorSerial(FakeSerialBase):
            def write(self, payload: bytes) -> int:
                outputs = {
                    "version": version_output(),
                    "cfg": cfg_output(),
                    "probe": probe_output(),
                    "status": status_output(),
                    "sleep": sync_output("sleep"),
                    "wake": async_output("wake", 0),
                    "busrecover confirm": sync_output("busrecover"),
                    "state": recovery_state_output(),
                    "init": async_output("init", 51),
                    "drv": drv_output(),
                }
                self.buffer.extend(outputs[payload.decode().strip()].encode())
                return len(payload)

        self.install_serial(NoSensorSerial)
        capture_limit = 40000
        for streamed in (True, False):
            with self.subTest(raw_transcript_out=streamed), \
                    tempfile.TemporaryDirectory() as temporary:
                raw = Path(temporary) / "raw.txt"
                json_path = Path(temporary) / "result.json"
                markdown_path = Path(temporary) / "result.md"
                arguments = [
                    "--port", "FAKE", "--profile", "arduino", "--fixture", "no-sensor",
                    "--startup-delay-s", "0", "--idle-gap-s", "0.01",
                    "--skip-default-commands", "--command", "version", "--command", "cfg",
                    "--command", "probe", "--command", "drv", "--allow-reduced-soak-gate",
                    "--expected-firmware-commit", "abcdef1", "--operator", "test",
                    "--board", "fake", "--include-long-soak", "--soak-duration-s", "20",
                    "--soak-cycle-delay-s", "0", "--json-out", str(json_path),
                    "--markdown-out", str(markdown_path), "--quiet",
                ]
                if streamed:
                    arguments.extend(["--raw-transcript-out", str(raw)])
                args = runner.parse_args(arguments)
                # With a raw file, memory holds less than the file; without
                # one, memory holds the whole transcript up to its limit.
                memory_limit = 10000 if streamed else capture_limit
                with patch.object(runner, "MAX_TRANSCRIPT_BYTES", capture_limit), \
                        patch.object(runner, "MAX_TRANSCRIPT_MEMORY_BYTES", memory_limit):
                    result = runner.make_result(args)
                    runner.write_outputs(args, result)
                artifact = json.loads(json_path.read_text(encoding="utf-8"))
                markdown = markdown_path.read_text(encoding="utf-8")

                self.assertEqual("FAIL", result["overall_status"])
                self.assertIn("capture limit", result["serial_failure"]["message"])
                soak = result["soak"]
                self.assertEqual("FAIL", soak["status"])
                self.assertTrue(soak["started"])
                self.assertNotIn("did not start", soak["reason"])
                self.assertIn("capture limit", soak["reason"])
                self.assertIn(f"after {soak['cycle_count']} complete cycles", soak["reason"])
                self.assertGreaterEqual(soak["cycle_count"], 2)
                self.assertEqual(soak["cycle_count"] + 1, soak["incomplete_cycle"])
                self.assertEqual(
                    sum(sum(counts.values()) for counts in soak["command_counts"].values()),
                    soak["command_count"],
                )
                self.assertGreater(
                    soak["command_count"],
                    soak["cycle_count"] * len(runner.NO_SENSOR_SOAK_COMMANDS),
                )
                self.assertEqual(0, soak["failure_count"])
                self.assertEqual(0, soak["reset_count"])
                # The fake soak can finish within one Windows clock tick.
                self.assertIsInstance(soak["elapsed_s"], float)
                self.assertGreaterEqual(soak["elapsed_s"], 0.0)
                self.assertEqual(soak, artifact["soak"])
                self.assertIn(f"Cycles: `{soak['cycle_count']}`", markdown)
                capture = result["transcript_capture"]
                self.assertTrue(capture["limit_exceeded"])
                self.assertEqual(capture_limit, capture["limit_bytes"])
                self.assertEqual(streamed, capture["streamed_to_raw_file"])
                self.assertEqual(not streamed, capture["memory_complete"])

                if streamed:
                    raw_bytes = raw.read_bytes()
                    raw_text = raw_bytes.decode("utf-8")
                    self.assertLessEqual(len(raw_bytes), capture_limit)
                    self.assertTrue(raw_text.endswith(runner.TRANSCRIPT_LIMIT_MARKER + "\n"))
                    self.assertIn(f"### soak cycle {soak['cycle_count']} ", raw_text)
                    self.assertGreater(raw_text.count("### soak cycle"),
                                       result["transcript"].count("### soak cycle"))
                    self.assertNotIn("transcript", artifact)
                    self.assertEqual(len(raw_bytes), artifact["raw_transcript"]["bytes"])
                    self.assertEqual(hashlib.sha256(raw_bytes).hexdigest(),
                                     artifact["raw_transcript"]["sha256"])
                    self.assertIn("Transcript not embedded", markdown)
                    self.assertNotIn("### soak cycle", markdown)
                else:
                    self.assertFalse(raw.exists())
                    self.assertIn(runner.TRANSCRIPT_LIMIT_MARKER, artifact["transcript"])
                    self.assertLessEqual(len(artifact["transcript"].encode("utf-8")),
                                         capture_limit)


class BoundsAndSelfTestTests(unittest.TestCase):
    def assert_parse_fails(self, arguments) -> None:
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            runner.parse_args(arguments)

    def test_parse_args_rejects_unbounded_values(self) -> None:
        for option in (
            "--startup-delay-s", "--command-timeout-s", "--write-timeout-s",
            "--idle-gap-s", "--soak-duration-s", "--soak-cycle-delay-s",
        ):
            with self.subTest(option=option):
                self.assert_parse_fails([option, "nan"])
        self.assert_parse_fails(["--stress-count", str(runner.MAX_STRESS_COUNT + 1)])
        self.assert_parse_fails(["--sample-rate-count", "1", "--sample-rate-channel", "4"])
        self.assert_parse_fails([
            "--channel-count", "2", "--sample-rate-count", "1",
            "--sample-rate-channel", "2",
        ])
        self.assert_parse_fails(["--address", "0x29"])
        self.assert_parse_fails(["--mode-sample-count", "0"])
        self.assert_parse_fails(["--soak-sample-count", str(runner.MAX_SAMPLE_RATE_COUNT + 1)])
        self.assert_parse_fails(["--include-long-soak", "--channel-count", "2", "--sample-rate-channel", "2"])

    def test_reduced_soak_requires_explicit_scope_acknowledgement(self) -> None:
        arguments = [
            "--dry-run", "--fixture", "no-sensor", "--skip-default-commands",
            "--command", "version", "--include-long-soak",
            "--soak-duration-s", "1",
        ]
        self.assert_parse_fails(arguments)
        args = runner.parse_args(arguments + ["--allow-reduced-soak-gate"])
        result = runner.make_result(args)
        self.assertEqual("custom_reduced", result["base_matrix_scope"])
        self.assertFalse(result["default_matrix_included"])
        self.assertEqual("custom_reduced", result["soak"]["base_matrix_scope"])
        self.assertIn("Base matrix scope: `custom_reduced`", runner.render_markdown(result))

    def test_parser_self_test_passes(self) -> None:
        self.assertEqual(0, runner.main(["--parser-self-test", "--quiet"]))

    def test_unknown_and_require_run_exit_codes(self) -> None:
        original_make = runner.make_result
        original_write = runner.write_outputs
        try:
            runner.make_result = lambda _args: {"overall_status": "UNKNOWN"}
            runner.write_outputs = lambda _args, _result: None
            self.assertEqual(3, runner.main(["--quiet"]))
        finally:
            runner.make_result = original_make
            runner.write_outputs = original_write
        self.assertEqual(2, runner.main(["--quiet", "--require-run"]))


if __name__ == "__main__":
    unittest.main()
