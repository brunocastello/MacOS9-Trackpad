#include "Retro68.r"

type 'Scrl' {
    RETRO68_CODE_TYPE
};

resource 'Scrl' (128, sysheap, locked) {
    dontBreakAtEntry, $$read("ScrollHook.flt");
};
