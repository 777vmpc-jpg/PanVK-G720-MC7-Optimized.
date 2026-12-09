/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
/* Startup policy only. PSI is system-wide; negative means unavailable.
 * Never increase compiler parallelism based on an unavailable metric. */
struct mc7_p33_budget {
    const char *compile_slots,*upload_workers,*upload_batch,*upload_inflight,*upload_min;
    bool ample,constrained;
};
static inline struct mc7_p33_budget mc7_p33_budget(unsigned available,double mem_psi,double cpu_psi){
    bool constrained=(available>0&&available<1536u)||mem_psi>=5.;
    bool ample=available>=3584u&&mem_psi>=0.&&mem_psi<5.&&cpu_psi>=0.&&cpu_psi<10.;
    bool dual_slots=!constrained&&(available>=2048u||ample);
    return (struct mc7_p33_budget){
        .compile_slots=dual_slots?"2":"1",
        .upload_workers=ample?"3":"2",
        .upload_batch=constrained?"16":ample?"32":"24",
        .upload_inflight=constrained?"48":ample?"96":"64",
        .upload_min=ample?"524288":"1048576",
        .ample=ample,.constrained=constrained
    };
}
