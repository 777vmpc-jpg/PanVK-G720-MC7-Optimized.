/* SPDX-License-Identifier: GPL-3.0-or-later
 * R63: bounded Vulkan graphics SPIR-V optimization with the pinned
 * Khronos optimizer. No fast math, precision demotion, or interface edits. */
#include <spirv-tools/optimizer.hpp>
#include <spirv-tools/libspirv.hpp>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <new>
extern "C" int mc7_r63_optimize(const uint32_t *words,size_t n,uint32_t **out,size_t *out_n,int deep) {
    *out=nullptr;*out_n=0;
    if(!words||n<256||n>16384||words[0]!=0x07230203u||words[3]>32768)return 0;
    unsigned entries=0,local_vars=0,loads=0,stores=0;
    for(size_t i=5;i<n;){
        unsigned wc=words[i]>>16,op=words[i]&65535u;
        if(!wc||wc>n-i)return 0;
        if(op==15){ // OpEntryPoint: Vertex 0, Fragment 4
            if(wc<4||(words[i+1]!=0&&words[i+1]!=4))return 0;
            ++entries;
        }
        if(op==59&&wc>=4&&words[i+3]==7)++local_vars; // Function storage
        if(op==61)++loads;
        if(op==62)++stores;
        i+=wc;
    }
    if(entries!=1||!local_vars||loads<8||stores<4)return 0;
    try {
        spvtools::SpirvTools validator(SPV_ENV_VULKAN_1_3);
        if(!validator.Validate(words,n))return -1;
        spvtools::Optimizer opt(SPV_ENV_VULKAN_1_3);
        opt.RegisterPass(spvtools::CreateLocalAccessChainConvertPass());
        opt.RegisterPass(spvtools::CreateLocalSingleBlockLoadStoreElimPass());
        opt.RegisterPass(spvtools::CreateLocalSingleStoreElimPass());
        opt.RegisterPass(spvtools::CreateDeadBranchElimPass());
        if(deep){
            /* Explicit opt-in: preserve bindings, specialization constants
             * and exact arithmetic decorations. No fast math or FP16. */
            opt.RegisterPass(spvtools::CreateLocalRedundancyEliminationPass());
            opt.RegisterPass(spvtools::CreateSimplificationPass());
            opt.RegisterPass(spvtools::CreateRedundancyEliminationPass());
            opt.RegisterPass(spvtools::CreateCFGCleanupPass());
        }
        opt.RegisterPass(spvtools::CreateAggressiveDCEPass(true));
        spvtools::OptimizerOptions options;
        options.set_preserve_bindings(true);
        options.set_preserve_spec_constants(true);
        options.set_run_validator(true);
        std::vector<uint32_t> result;
        if(!opt.Run(words,n,&result,options))return -1;
        if(result.size()>=n||!validator.Validate(result))return 0;
        auto *copy=static_cast<uint32_t*>(std::malloc(result.size()*sizeof(uint32_t)));
        if(!copy)return -1;
        std::memcpy(copy,result.data(),result.size()*sizeof(uint32_t));
        *out=copy;*out_n=result.size();
        return 1;
    }catch(const std::bad_alloc&){return -1;}
}
