/* P47: shared presentation-only balance. The actual visible destination
 * extent is supplied by the caller, not a hard-coded panel resolution.
 * Allow at most 8% relative anisotropy, crop the remainder centrally.
 * Ratio = destination aspect / source aspect. Fit remains untouched. */
#pragma once
#define MC7_P47_STRETCH_LIMIT 1.08
static inline double mc7_p47_keep(double wider_ratio){
    return wider_ratio<=MC7_P47_STRETCH_LIMIT?1.0:MC7_P47_STRETCH_LIMIT/wider_ratio;
}
