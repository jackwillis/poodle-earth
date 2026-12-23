<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Running Poodle Earth in an emulator

Poodle Earth is built for a real PowerPC Mac running Classic Mac OS. If you
have no such Mac, you can try it in an emulator or in your browser. Third-party
emulators and operating systems are not included with Poodle Earth.

Get the files from the [latest release](https://github.com/jackwillis/poodle-earth/releases/latest).

## Infinite Mac (in your browser)

1. Visit [Infinite Mac](https://infinitemac.org/) and choose a PowerPC Mac OS
   environment.
2. Import the Poodle Earth `.sit` archive using that environment's file-import
   instructions. The method varies between machines.
3. Expand the archive inside the emulated Mac and open Poodle Earth.

Poodle Earth has been tested in Infinite Mac with PowerPC Mac OS 7.1.2 and
later.

## ClassicMac (desktop emulator)

1. Download [ClassicMac](https://github.com/amcchord/ClassicMac/releases/tag/v4.7.0)
   for your computer.
2. Follow ClassicMac's instructions to configure a PowerPC Mac OS guest using
   your own appropriately licensed system media.
3. Download the hybrid `.iso` from the release page and attach it as a CD-ROM.
4. In Finder, copy Poodle Earth and the accompanying files to the guest's
   writable disk, then launch the copy.

Poodle Earth has been tested in ClassicMac emulating a Power Mac G4 with Mac OS
9.2.1. ClassicMac also has a separate Mac OS X Tiger profile; Poodle Earth does
not currently ship a native Mac OS X version.
