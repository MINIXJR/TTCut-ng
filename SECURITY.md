# Security Policy

## Supported versions

Only the latest release receives security fixes. TTCut-ng is beta software
maintained by one person in their spare time.

## Reporting a vulnerability

Please do **not** open a public issue for a security problem.

Report it privately: open the **Security** tab of this repository and choose
**Report a vulnerability**. Only the maintainer can see the report.

Please include:

- the version (or commit) and your distribution, Qt and FFmpeg versions
- what an attacker could achieve, and what they need for it
- steps to reproduce; a small sample file is ideal
- a backtrace or AddressSanitizer output, if you have one

Please do not attach complete recordings or files with personal data, a
minimal crafted sample is enough.

## What to expect

I try to answer within two weeks. If the report is confirmed, I fix it in the
next release and credit you in the release notes, if you wish. Please give me
a reasonable time to fix it before you publish details. There is no bug bounty.

## Scope

TTCut-ng opens media files from untrusted sources. In scope are problems in its
own code, for example:

- memory errors or code execution when opening or cutting a crafted video,
  audio, subtitle or project file
- command injection through file names or file contents
- writing or deleting files outside the chosen output and temporary directories

Out of scope:

- bugs in FFmpeg/libav, libmpeg2, libmpv or Qt: please report them there,
  unless TTCut-ng uses them incorrectly
- crashes without a security impact: please open a normal issue
