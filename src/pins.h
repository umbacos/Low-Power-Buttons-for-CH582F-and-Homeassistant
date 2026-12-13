#ifndef PANEL_PINS_H
#define PANEL_PINS_H

// Each pair shares one BTHome slot. The second input emits double_press.
#define BUTTONS(X) \
    X(A, 12) X(A, 13) X(A, 14) X(A, 15) X(A, 4) \
    X(A, 5) X(A, 8) X(A, 9) X(A, 10) X(A, 11) \
    X(B, 4) X(B, 7) X(B, 10) X(B, 11) X(B, 12) \
    X(B, 13) X(B, 14) X(B, 15) X(B, 22) X(B, 23)

#endif
