# Mac OS 9 trackpad driver for the iBook G4 (mid 2005)

The built-in USB trackpad of the 12" iBook G4 (PowerBook6,7, 05AC:030B) is very slow under Mac OS 9,
which treats it as a basic mouse. This driver switches it to its sensor mode and does the pointer work
itself.

| Part | What it does |
|---|---|
| `driver/` | "Trackpad Driver", for the Extensions folder: pointer, button, tap to click, two-finger secondary (Control) click. `TrackpadLog` shows and tunes it. |
| `scroll/` | "TrackpadScroll", an application that turns on two-finger scrolling until restart. Experimental. |
| `tests/` | Checks of the motion code that run on any computer: `cc -Idriver tests/motion_test.c`. |

Builds run on GitHub Actions with Retro68 (`.github/workflows/build.yml`).

Tested only on one iBook G4 with Mac OS 9.2.2. A driver can hang the machine: hold Shift at startup to
disable extensions, then remove it.

The sensor protocol was learned from the Linux `appletouch` driver; the code here is written from scratch.
The shape of the USB class driver follows Apple's conventions as shown by
piperamirez/lofree-flow2-os9-driver and downwithbgp/USBMIDI9. Developed with the help of Claude
(Anthropic).
