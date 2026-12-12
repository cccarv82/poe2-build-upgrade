# Security Policy

## Supported versions

Only the latest release receives fixes.

| Version | Supported |
|---|---|
| latest `1.x` | ✅ |
| older | ❌ |

## Reporting a vulnerability

Please **do not open a public issue** for security problems. Report them privately through [GitHub's private vulnerability reporting](https://github.com/cccarv82/poe2-build-upgrade/security/advisories/new).

Include what you found, how to reproduce it and its impact. You will get an answer within a few days, and credit in the release notes if you wish.

Examples of what counts:

- The plugin writing outside its own folder, or reading files it should not
- A crafted data or settings file that crashes POEFixer or runs code
- The Tester report leaking personal data (character or account names, memory addresses, file paths outside the plugin folder)
- A release artifact that does not match the source

## Scope note

This plugin runs inside POEFixer, which reads game memory. Problems in POEFixer itself, or the Terms-of-Use risk of using such tools, are out of scope here.
