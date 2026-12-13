# Mac OS 9 trackpad driver for the iBook G4 (mid 2005)

> [!CAUTION]
> ### 🤖 AI-Generated Code Ahead
> **This entire repository was crafted with the help of AI.**
>
> If you are allergic to neural networks, synthesized functions, or autocomplete on steroids, **this repository is not for you**.
> You are kindly invited to close this page and write your code line-by-line in `ed` or `vim`. Everyone else, enjoy!

The built-in USB trackpad of the 12" iBook G4 (PowerBook6,7, 05AC:030B) is very slow under Mac OS 9,
which treats it as a basic mouse. This driver switches it to its sensor mode and does the pointer work
itself.

| Part | What it does |
|---|---|
| `driver/` | "Trackpad Driver", for the Extensions folder: pointer, button, tap to click, two-finger secondary (Control) click. `TrackpadLog` shows and tunes it. |
| `scroll/` | Two-finger vertical scrolling of the window under the pointer. 68K code the driver carries and switches on at the first two-finger swipe. Experimental. |
| `panel/` | "Trackpad Gestures", the control panel: speeds, each gesture on or off, with animated pictures. |
| `tests/` | Checks of the motion code that run on any computer: `cc -Idriver tests/motion_test.c`. |

Builds run on GitHub Actions with Retro68 (`.github/workflows/build.yml`).

Tested only on one iBook G4 with Mac OS 9.2.2. A driver can hang the machine: hold Shift at startup to
disable extensions, then remove it.

## Contributors

- [Bruno Castelló](https://github.com/brunocastello) — the idea, the direction, every decision about how
  it should feel, and the testing on the real thing.
- [Claude](https://claude.com/claude-code) (Anthropic's Claude Sonnet 5.5, by way of Claude Code) — the
  code, written in conversation with Bruno.

## Thanks

The sensor protocol was learned from the Linux `appletouch` driver; the code here is written from scratch.
The shape of the USB class driver follows Apple's conventions as shown by
[piperamirez/lofree-flow2-os9-driver](https://github.com/piperamirez/lofree-flow2-os9-driver) and
[downwithbgp/USBMIDI9](https://github.com/downwithbgp/USBMIDI9).
[Retro68](https://github.com/autc04/Retro68) makes the Mac OS 9 binaries.

## Licence

MIT — see [LICENSE](LICENSE). Copyright © 2026 Bruno Castelló.

Apple's Universal Interfaces, fetched by the build, are under Apple's SDK licence and are not covered by
the MIT grant.
