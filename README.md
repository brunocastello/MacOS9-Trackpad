# Mac OS 9 trackpad driver for the iBook G4 (mid 2005)

> [!CAUTION]
> ### 🤖 AI-Generated Code Ahead
> **This entire repository was crafted with the help of AI.**
>
> If you are allergic to neural networks, synthesized functions, or autocomplete on steroids, **this repository is not for you**.
> You are kindly invited to close this page and write your code line-by-line in `ed` or `vim`. Everyone else, enjoy!

The 12" iBook G4 (PowerBook6,7) has a USB trackpad that Mac OS 9 treats as a basic mouse, very slowly.
This driver switches it to its sensor mode and adds:

- a fast, smooth pointer
- tap to click, two-finger secondary (Control) click, tap and drag
- two-finger vertical scrolling of the window under the pointer
- a "Trackpad" control panel for speeds and gestures

Download and installation: see [Releases](https://github.com/brunocastello/MacOS9-Trackpad/releases).
Tested only on one iBook G4 with Mac OS 9.2.2.

Sources are in `driver/`, `scroll/` and `panel/`; GitHub Actions builds them with
[Retro68](https://github.com/autc04/Retro68). `cc -Idriver tests/motion_test.c` checks the motion code.

## Thanks

The sensor protocol was learned from the Linux `appletouch` driver; the code here is written from scratch.
The USB class driver follows Apple's conventions as shown by
[lofree-flow2-os9-driver](https://github.com/piperamirez/lofree-flow2-os9-driver) and
[USBMIDI9](https://github.com/downwithbgp/USBMIDI9).

## Licence

MIT, see [LICENSE](LICENSE). Apple's Universal Interfaces, fetched by the build, are under Apple's own
licence.
