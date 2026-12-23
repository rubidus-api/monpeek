#ifndef MONPEEK_HELP_H
#define MONPEEK_HELP_H

#include <windows.h>

/* String resource holding "vX.Y.Z", built from VER.txt. */
#define MP_IDS_VERSION 1

#ifndef RC_INVOKED
/* TRUE when Windows is shown in Korean: Korean texts, otherwise English. */
BOOL mp_ui_korean(void);

/* Shows the help window owned by `owner`, or brings the open one forward: name,
 * version, copyright, links to copy or open, and how to use the program. */
void mp_help_show(HWND owner);

/* Call before dispatching a message. Handles Tab, Enter and Esc in the help
 * window; TRUE means the message is used up. */
BOOL mp_help_key(const MSG *m);
#endif

#endif /* MONPEEK_HELP_H */
