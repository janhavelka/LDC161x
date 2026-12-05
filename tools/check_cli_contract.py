#!/usr/bin/env python3
from __future__ import annotations

import pathlib
import re
import sys

from ldc161x_cli_contract import (
    ANSI,
    COMMAND_SPECS,
    STALE_COMMANDS,
    compare_cpp_command_specs,
    parse_cpp_command_specs,
    validate_contract,
)

ROOT = pathlib.Path(__file__).resolve().parents[1]
REQUIRED_COMMON = ("BoardConfig.h", "Ldc161xCli.h", "Ldc161xCli.cpp")


def fail(message: str) -> None:
    print(f"CLI contract FAILED: {message}")
    raise SystemExit(1)


def read(path: pathlib.Path, label: str) -> str:
    if not path.exists():
        fail(f"missing {label}: {path.as_posix()}")
    return path.read_text(encoding="utf-8", errors="replace")


def require(source: str, pattern: str, message: str, flags: int = 0) -> None:
    if re.search(pattern, source, flags) is None:
        fail(message)


def require_ansi(source: str, name: str, value: str) -> None:
    numeric = value.removeprefix("\x1b")
    encoded = rf"(?:\\x1[bB]|\\033){re.escape(numeric)}"
    if re.search(encoded, source) is None:
        fail(f"Arduino CLI missing exact ANSI {name} sequence {value!r}")


def require_bounded_unsigned_parser(source: str) -> None:
    parser = re.search(
        r"\bbool\s+parseUnsigned\s*\(\s*const\s+char\s*\*\s*\w+\s*,\s*"
        r"uint64_t\s+(?P<bound>[A-Za-z_]\w*)\s*,[^)]*\)\s*\{"
        r"(?P<body>.*?)\n\}",
        source,
        re.DOTALL,
    )
    if parser is None:
        fail("Arduino CLI must define bounded numeric parsing")

    bound = re.escape(parser.group("bound"))
    if re.search(
        rf"\bparsed\s*>\s*{bound}\b|\b{bound}\s*<\s*parsed\b",
        parser.group("body"),
    ) is None:
        fail("Arduino numeric parsing must enforce its caller-provided upper bound")


def require_ambiguous_transaction_mapping(source: str) -> None:
    mapping = re.search(
        r"LDC161x::Status\s+mapTransactionErr\s*\([^)]*\)\s*\{"
        r"(?P<body>.*?)\n\}",
        source,
        re.DOTALL,
    )
    if mapping is None:
        fail("ESP32 transport must define transaction-specific error mapping")
    invalid_state = re.search(
        r"if\s*\(\s*error\s*==\s*ESP_ERR_INVALID_STATE\s*\)\s*\{"
        r"(?P<body>.*?)\n\s*\}",
        mapping.group("body"),
        re.DOTALL,
    )
    if (invalid_state is None or
            "LDC161x::Err::I2C_ERROR" not in invalid_state.group("body") or
            "LDC161x::Err::I2C_BUS" in invalid_state.group("body")):
        fail("IDF 5.5 ambiguous transaction state must map only to generic I2C_ERROR")


def check_table_and_behavior(source: str) -> None:
    errors = compare_cpp_command_specs(source, "Arduino CLI")
    if errors:
        fail("\n  - ".join(("firmware command-table parity errors:", *errors)))

    if source.count("COMMAND_SPECS") < 2:
        fail("Arduino COMMAND_SPECS must drive lookup/help, not be an unused declaration")
    require(
        source,
        r"(?:\bswitch\s*\([^)]*(?:(?:\.|->)id|CommandId)|"
        r"\bhandleCommand\s*\(\s*id\s*,)",
        "Arduino dispatch must use the table-resolved CommandId",
    )
    require(source, r"for\s*\([^)]*COMMAND_SPECS|COMMAND_SPECS\s*\[",
            "Arduino help/lookup must iterate the command table")

    for stale in STALE_COMMANDS:
        if re.search(rf'"{re.escape(stale)}"', source):
            fail(f"stale Arduino command token remains: {stale}")

    for color, escape in ANSI.items():
        require_ansi(source, color, escape)
    require(source, r"\bcolorEnabled\b|\b_colorEnabled\b",
            "Arduino CLI must allow ANSI colors to be disabled")

    require(source, r"\b(?:requireConfirm(?:ation)?|isConfirm(?:ed)?)\b",
            "Arduino mutations/destructive reads need an explicit confirmation guard")
    require_bounded_unsigned_parser(source)
    require(source, r"end\s*==\s*text|end\s*==\s*token",
            "Arduino numeric parsing must reject an empty conversion")
    require(source, r"\*end\s*!=\s*'\\0'",
            "Arduino numeric parsing must reject trailing characters")
    require(source, r"char\s+\w+\s*\[\s*(?:(?:64|96|128|160|192|256)|MAX_LINE_LENGTH\s*\+\s*1U?)\s*\]",
            "Arduino CLI input must remain fixed-capacity")
    require(source, r"\b(?:rejectExtraArguments|noMoreArguments|requireEnd)\b",
            "Arduino CLI must reject unexpected extra arguments")

    require(source, r"OperationOwner::COMMAND", "Arduino CLI must identify core command ownership")
    require(source, r"OperationOwner::SESSION", "Arduino CLI must identify CLI session ownership")
    require(source, r"SessionKind::SELFTEST|SessionKind::SELF_TEST",
            "Arduino CLI must expose a distinct selftest session")
    require(source, r"SessionKind::DISCOVER",
            "Arduino CLI must expose protocol-qualified discovery as a session")
    require(source, r"SessionKind::STRESS_ID",
            "Arduino CLI must expose bounded identity stress")
    require(source, r"SessionKind::STRESS_RESET",
            "Arduino CLI must expose bounded confirmed reset stress")
    require(source, r"SessionKind::STRESS_BUS_FREQ",
            "Arduino CLI must expose bounded confirmed bus-frequency stress")
    require(source, r"\.poll\s*\([^,]+,\s*1U?\s*\)",
            "Arduino cooperative service must call poll(now, 1)")
    for envelope in ("CLI scheduled:", "CLI result:", "CLI preview:"):
        if envelope not in source:
            fail(f"Arduino CLI missing stable envelope: {envelope}")

    for field in (
        "address=", "variant=", "variant_channels=", "selected=", "mode=",
        "ref_source=", "ref_hz=", "tolerance_ppm=", "deglitch=",
        "activation=", "timeout_ms=", "rp_override=", "auto_amplitude=",
        "high_current=", "intb_config=", "error_reporting=", "revision=",
        "applied=", "active=", "session=", "operation=", "kind=", "phase=",
        "transfers=", "requested=", "completed=", "deadline_ms=", "outcome=",
        "effects=", "reg=", "channel=", "code=", "detail=", "msg=",
        "valid=", "fresh=", "error=", "newer_pending=", "completed_ms=",
        "effects_names=", "platform=", "framework=", "framework_version=",
        "idf_version=", "target=", "i2c_backend=", "frequency_hz=",
    ):
        if field not in source:
            fail(f"Arduino CLI missing required cfg/progress/result/batch field {field!r}")
    for label in ("status_before", "status_after"):
        require(
            source,
            rf'printDeviceStatus\s*\([^;]*"{label}"\s*\)',
            f"Arduino batch output must expose {label}= evidence",
        )

    parsed_ids = {spec.canonical: spec.command_id for spec in parse_cpp_command_specs(source)}
    if parsed_ids.get("probe") == parsed_ids.get("selftest"):
        fail("Arduino probe and selftest must have distinct command IDs/implementations")

    # Detailed help must expose the metadata already carried by each fixed
    # command row instead of maintaining a second prose-only command list.
    for token in (
        "help command=", "aliases=", "section=", "execution=", "safety=",
        "fixture=", "busy_allowed=", "synopsis:", "spec->description", "evidence=",
    ):
        if token not in source:
            fail(f"Arduino detailed help missing metadata field {token!r}")

    # Discovery is deliberately device-specific.  Every candidate is
    # qualified with complete 16-bit identity-register reads; an address-only
    # ACK is neither discovery nor admission for this silicon.
    require(source, r"FIRST_LDC_ADDRESS\s*=\s*0x2A",
            "Arduino discovery must test the ADDR_GND address 0x2A")
    require(source, r"LAST_LDC_ADDRESS\s*=\s*0x2B",
            "Arduino discovery must test the ADDR_VDD address 0x2B")
    require(source, r"_platform\.i2cReadRegister\s*\([^;]*REG_MANUFACTURER_ID",
            "Arduino discovery must fully read MANUFACTURER_ID")
    require(source, r"_platform\.i2cReadRegister\s*\([^;]*REG_DEVICE_ID",
            "Arduino discovery must fully read DEVICE_ID")
    if "i2cProbe" in source or "I2cProbeResult" in source:
        fail("Arduino CLI must not retain address-only discovery callbacks")

    for token in (
        "data_under=", "data_over=", "data_watchdog=",
        "data_amplitude_high=", "data_amplitude_low=", "status_under=",
        "status_over=", "status_watchdog=", "status_amplitude_high=",
        "status_amplitude_low=", "status_zero_count=", "data_ready=",
        "encoded=",
    ):
        if token not in source:
            fail(f"Arduino full ERROR_CONFIG output missing {token!r}")
    for token in (
        "effectNames", "registerName", "printRegisterValue",
        "register_decode name=CONFIG", "register_decode name=MUX_CONFIG",
        "register_decode name=ERROR_CONFIG", '"desired"', '"staged"',
    ):
        if token not in source:
            fail(f"Arduino deep diagnostic surface missing {token!r}")


def main() -> int:
    contract_errors = validate_contract()
    if contract_errors:
        fail("invalid host contract: " + "; ".join(contract_errors))

    common_dir = ROOT / "examples" / "common"
    bringup_main = ROOT / "examples" / "01_basic_bringup_cli" / "main.cpp"
    idf_main = ROOT / "examples" / "esp_idf" / "basic" / "main" / "main.cpp"
    idf_cmake = ROOT / "examples" / "esp_idf" / "basic" / "main" / "CMakeLists.txt"
    shared_cli = common_dir / "Ldc161xCli.cpp"
    transport = ROOT / "examples" / "esp32" / "I2cMasterTransport.cpp"
    version_script = ROOT / "scripts" / "generate_version.py"
    gitignore = ROOT / ".gitignore"

    for name in REQUIRED_COMMON:
        read(common_dir / name, f"common helper {name}")
    arduino_text = read(bringup_main, "bringup CLI example")
    idf_text = read(idf_main, "ESP-IDF CLI example")
    idf_cmake_text = read(idf_cmake, "ESP-IDF example build definition")
    cli_text = read(shared_cli, "shared Arduino CLI implementation")
    cli_header_text = read(common_dir / "Ldc161xCli.h", "shared Arduino CLI header")
    transport_text = read(transport, "shared ESP32 example transport")
    version_text = read(version_script, "version generator")
    gitignore_text = read(gitignore, "Git ignore rules")

    if "Ldc161xCli.h" not in arduino_text:
        fail("Arduino example must use shared Ldc161xCli.h")
    if re.search(r"\b(?:Wire|TwoWire)\b", arduino_text):
        fail("Arduino example must use the explicit ESP-IDF new-master owner, not Wire")
    if "esp32_i2c::writeRead" not in arduino_text:
        fail("Arduino example must inject the shared ESP32 new-master transport")
    if "Ldc161xCli.h" in idf_text:
        fail("ESP-IDF example must use its native fixed-buffer CLI")
    if "esp32_i2c::readRegisterAt" not in arduino_text:
        fail("Arduino discovery adapter must use protocol-complete register reads")
    if "esp32_i2c::setFrequency" not in arduino_text:
        fail("Arduino owner must expose transactional device-handle frequency changes")
    for field in ("firmware_git=", "firmware_status=", "build_timestamp="):
        if field not in cli_text:
            fail(f"Arduino version output missing provenance field {field!r}")
    if "i2c_master_probe" in arduino_text or "i2c_master_probe" in cli_text:
        fail("Arduino discovery must not use address-only i2c_master_probe")
    if "i2cRecover" not in cli_text or "Owner reinitialized I2C bus" not in cli_text:
        fail("Arduino CLI must expose explicit owner-controlled bus recovery")
    if "i2c_master_transmit_receive" not in transport_text or "clampTimeoutMs(timeoutMs)" not in transport_text:
        fail("combined write-read must use one bounded new-master transaction")
    require_ambiguous_transaction_mapping(transport_text)
    write_start = transport_text.find("LDC161x::Status write(")
    write_read_start = transport_text.find("LDC161x::Status writeRead(", write_start)
    intb_start = transport_text.find("LDC161x::Status intbAsserted(", write_read_start)
    discovery_start = transport_text.find("LDC161x::Status readRegisterAt(")
    uptime_start = transport_text.find("uint64_t uptimeMs()", discovery_start)
    if (min(write_start, write_read_start, intb_start, discovery_start, uptime_start) < 0 or
            "mapTransactionErr(" not in transport_text[write_start:write_read_start] or
            "mapTransactionErr(" not in transport_text[write_read_start:intb_start] or
            "mapTransactionErr(" not in transport_text[discovery_start:uptime_start]):
        fail("every physical I2C transaction path must use ambiguous-safe error mapping")
    for token in (
        "i2c_master_bus_rm_device", "i2c_del_master_bus", "reopen(context)",
    ):
        if token not in transport_text:
            fail("owner recovery must rebuild the owned bus/device lifecycle")
    recover_start = transport_text.find("LDC161x::Status recover(Context& context)")
    recover_end = transport_text.find("LDC161x::Status write(", recover_start)
    recover_text = transport_text[recover_start:recover_end]
    if (recover_start < 0 or recover_end < 0 or
            "i2c_master_bus_reset" in recover_text or
            "i2c_master_probe" in recover_text):
        fail("ambiguous owner recovery must not pulse lines or address-probe")
    if "i2c_master_probe" in transport_text:
        fail("shared LDC transport must not expose unsafe address-only probing")
    for token in (
        "setFrequency(Context& context", "readRegisterAt(Context& context",
        "makeDeviceConfig(address, context.busConfig.frequencyHz)",
        "i2c_master_transmit_receive", "&registerAddress", "sizeof(bytes)",
    ):
        if token not in transport_text:
            fail(f"shared transport missing safe discovery/frequency token: {token}")

    for label, source in (("version generator", version_text), ("IDF build", idf_cmake_text)):
        if "--untracked-files=all" not in source or "--untracked-files=no" in source:
            fail(f"{label} must include untracked source in firmware cleanliness")
    if "status_result.returncode != 0" not in version_text:
        fail("version generation must not report clean when git status fails")
    no_args = version_text.find("if not args:")
    sync = version_text.find("_sync_outputs(project_root", no_args)
    identity = version_text.find("_append_build_metadata_defines(ENV, namespace, project_root)", no_args)
    if no_args < 0 or sync < 0 or identity < 0 or sync > identity:
        fail("generated headers must be synchronized before build identity is captured")
    if "LDC161X_GIT_STATUS_RESULT" not in idf_cmake_text:
        fail("ESP-IDF firmware must not report clean when git status fails")
    if "examples/esp_idf/basic/build/" not in gitignore_text:
        fail("generated ESP-IDF output must be ignored")

    style_text = read(common_dir / "CliStyle.h", "shared CLI style contract")
    check_table_and_behavior(cli_text + "\n" + cli_header_text + "\n" + style_text)
    print(f"CLI contract PASSED ({len(COMMAND_SPECS)} commands)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
