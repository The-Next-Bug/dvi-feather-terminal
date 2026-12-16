#ifndef DVT_MACROS_H
#define DVT_MACROS_H

// Small macros every library uses: one definition here, not one in each
// file. Header only (dvt_common's include directory).

// The elements of an array (not a pointer).
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

#endif
