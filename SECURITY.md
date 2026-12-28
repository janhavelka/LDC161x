# Security Policy

## Supported Versions

| Version | Supported          |
| ------- | ------------------ |
| 4.x     | :white_check_mark: |
| < 4.0   | :x:                |

## Reporting a Vulnerability

If you discover a security vulnerability within this library, please follow responsible disclosure:

1. **Do NOT** open a public GitHub issue.
2. Email the maintainer at: `info@thymos.cz`.
3. Include:
   - A description of the vulnerability
   - Steps to reproduce
   - Potential impact
   - Any suggested fixes (optional)

We will acknowledge receipt within 48 hours and aim to provide a fix or mitigation within 14 days for critical issues.

## Scope

This library is designed for embedded systems. Security considerations include:
- No dynamic memory allocation in steady state (reduces attack surface)
- No network code (networking is out of scope for this library)
- No persistent-storage ownership or NVS access in the library

## Security Best Practices for Users

- Validate external inputs before building a `Config`;
  `LDC161x::LDC161x::validateConfig()` checks a complete profile without any I2C
- Use hardware watchdogs in production deployments
- Track dependency updates, and repeat the I2C and hardware checks before
  moving a pinned framework or ESP-IDF version
