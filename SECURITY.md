# Security policy

Noted keeps your notes on your own PC, and can lock them with a password. If you find a way around that, please tell me privately first, so it can be fixed before others learn how.

## Report a security weakness

Open the **Security** tab of this repository and press **Report a vulnerability**. Only you and I can see the report. You need a free GitHub account.

Please don't open a public issue or discussion for it.

Things worth reporting this way:

- reading a locked note without its password or recovery code
- a note, picture or imported file that makes Noted run something it should not
- the installer or uninstaller touching files that are not Noted's
- anything that sends your notes off your PC without you asking
- a way to make Noted install an update that was not signed with the release key

## What to include

- the version of Noted (**Help > About Noted**) and of Windows
- the steps to make it happen
- what an attacker could do with it

Never send your own notes, passwords or recovery codes. Make up test ones.

## What happens next

I will answer as soon as I can, tell you what I find, and say when a fix is released. If you like, I will thank you by name in the release notes.

Fixes go into the newest release, so please check that you have it.

## How updates are protected

Noted can look for new versions on GitHub, if you choose that. It installs a downloaded installer only when it carries a valid signature from the project's release key, whose private half is not in this repository, and only when it is newer than the version you have.

## Ordinary bugs

For anything that is not a security weakness, use **Help > Report a problem** in Noted, or open an issue.
