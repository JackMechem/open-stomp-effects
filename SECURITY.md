# Security policy

## Reporting a problem

Please **don't open a public issue** for a security problem. Report it privately instead: on this repository's
**Security** tab, choose **Report a vulnerability** (GitHub's private reporting). Only the maintainer sees it.

Include what you found, how to reproduce it, and which version you used. Open Stomp is maintained by one person, so
replies can take a few days, but every report is read. Once it's fixed, the fix is released and the report can be made
public, crediting you if you'd like.

## What counts

- An effect in the library that does something an effect shouldn't: read or write outside its own memory, stall the
  pedal, or try to escape the firmware's sandbox.
- A published `.osfx` file that doesn't match its source, or an index entry whose SHA-256 doesn't match its file.

Not sure whether something counts? Report it privately anyway.

## Supported versions

Fixes go into the newest release, and into the newest beta when there is one. Please check that the problem is still
there in the newest version before reporting it.
