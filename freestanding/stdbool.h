/*
 * CLDiffRT - Minimal freestanding <stdbool.h> for -nostdinc builds.
 *
 * Purpose:
 *   Provides bool/true/false for freestanding C11 builds of the cldhashrt
 *   block layer. C++ always has a native bool, so this header is a no-op
 *   there.
 *
 * Role in the cldiffrt architecture:
 *   Only used by the freestanding verification build.
 *
 * Requirements:
 *   - Any freestanding C11/C++17/20 compiler.
 *
 * Compatibility:
 *   - C and C++.
 */

#ifndef CLDIFFRT_FREESTANDING_STDBOOL_H
#define CLDIFFRT_FREESTANDING_STDBOOL_H

#ifndef __cplusplus
#define bool _Bool
#define true 1
#define false 0
#endif

#define __bool_true_false_are_defined 1

#endif /* CLDIFFRT_FREESTANDING_STDBOOL_H */
