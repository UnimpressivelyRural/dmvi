# Is this safe?

No one can promise that any program is safe. This is what you can check for yourself.

## Check the download

Each release has a `SHA256SUMS.txt`. In PowerShell, in your download folder:

    Get-FileHash .\DMVI-*.zip -Algorithm SHA256

A match means you have the file that was published. It does **not** say the file is harmless. You can also upload it to [VirusTotal](https://www.virustotal.com). Some antivirus programs may flag a game mod because it changes a running game's memory. `dmvi.asi` is not code-signed.

You can read all of the source here and [build it yourself](BUILD.md). From 1.0.0-beta.3 on, GitHub builds the download from this source and signs that it did. To check that, with [GitHub's command line tool](https://cli.github.com):

    gh attestation verify DMVI-1.0.0-beta.4.zip --repo UnimpressivelyRural/dmvi

That tells you the download really is this code. It does **not** say the code is harmless either. Beta 1 and beta 2 were not built by GitHub.

## What the mod does on your PC

While the game runs, it:

* changes the running game's memory: your plate's text, how plate letters are placed, and whether the game's own button hints show while DMVI is open
* presses the shop's own buttons for you when you buy a plate style, and reads your in-game money to see that it worked
* reads your controller and keyboard while the DMVI screen is open, and keeps them from the game for that time
* reads the plate pictures from your own game files. No game file is changed.
* writes its log and notes (`dmvi-*`) next to itself

It has no code that connects to the internet, and it doesn't update itself.

## Reporting a problem

Open an issue. If it is a serious security hole, use **Security > Report a vulnerability** instead.
