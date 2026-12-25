/* SPDX-License-Identifier: GPL-3.0-or-later
 * R63: bounded Vulkan graphics SPIR-V optimization with the pinned
 * Khronos optimizer. No fast math, precision demotion, or interface edits. */
#include <spirv-tools/optimizer.hpp>
#include <spirv-tools/libspirv.hpp>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <new>
/* P64 (118.40.115): a module one of our passes rewrote, still valid? The
 * universal SPIR-V 1.6 rules (every version up to 1.6): structured control
 * flow, dominance and types; the buffer layouts are the module's own and
 * not checked. 1 valid; 0 not (msg: the first error); -1 no memory. */
extern "C" int mc7_spv_validate(const uint32_t *words,size_t n,char *msg,size_t msg_size){
    if(msg&&msg_size)msg[0]=0;
    try {
        spvtools::SpirvTools val(SPV_ENV_UNIVERSAL_1_6);
        std::string first;
        val.SetMessageConsumer([&first](spv_message_level_t level,const char *,const spv_position_t &,const char *m){
            if(first.empty()&&level<=SPV_MSG_ERROR&&m)first=m;
        });
        spvtools::ValidatorOptions options;
        options.SetSkipBlockLayout(true);
        options.SetAllowLocalSizeId(true);
        const bool ok=val.Validate(words,n,options);
        if(!ok&&msg&&msg_size)std::snprintf(msg,msg_size,"%s",first.c_str());
        return ok?1:0;
    }catch(const std::bad_alloc&){return -1;}
}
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

/* P163 (118.40.222): a pixel shader mc7_p163_lean.h has been through, without what can no longer happen in it. 1 and malloc'd words, or 0 (it stays as it is).
 * Bindings and specialisation constants stay; nothing in the list changes what is computed. */
extern "C" int mc7_p163_optimize(const uint32_t *words,size_t n,uint32_t **out,size_t *out_n){
    *out=nullptr;*out_n=0;
    if(!words||n<5||words[0]!=0x07230203u)return 0;
    try {
        spvtools::Optimizer opt(SPV_ENV_UNIVERSAL_1_6);
        opt.RegisterPass(spvtools::CreateDeadBranchElimPass())      /* no block nobody reaches, or the next but one gives up */
           .RegisterPass(spvtools::CreateUnifyConstantPass())
           .RegisterPass(spvtools::CreateMergeReturnPass())
           .RegisterPass(spvtools::CreateInlineExhaustivePass())
           .RegisterPass(spvtools::CreateEliminateDeadFunctionsPass())
           .RegisterPass(spvtools::CreateLocalMultiStoreElimPass())
           .RegisterPass(spvtools::CreateCCPPass())
           .RegisterPass(spvtools::CreateSimplificationPass())
           .RegisterPass(spvtools::CreateDeadBranchElimPass())
           .RegisterPass(spvtools::CreateBlockMergePass())
           .RegisterPass(spvtools::CreateRedundancyEliminationPass())
           .RegisterPass(spvtools::CreateIfConversionPass())
           .RegisterPass(spvtools::CreateCFGCleanupPass())
           .RegisterPass(spvtools::CreateLoopInvariantCodeMotionPass())
           .RegisterPass(spvtools::CreateAggressiveDCEPass(true));
        spvtools::OptimizerOptions options;
        options.set_preserve_bindings(true);
        options.set_preserve_spec_constants(true);
        options.set_run_validator(false);      /* the caller validates what comes out */
        std::vector<uint32_t> result;
        if(!opt.Run(words,n,&result,options)||result.size()<5)return 0;
        auto *copy=static_cast<uint32_t*>(std::malloc(result.size()*sizeof(uint32_t)));
        if(!copy)return 0;
        std::memcpy(copy,result.data(),result.size()*sizeof(uint32_t));
        *out=copy;*out_n=result.size();
        return 1;
    }catch(const std::bad_alloc&){return 0;}
}

/* P37: explicit set-0 binding contract, uniform texel buffers only.
 * Validate both modules. Never infer the runtime numeric format from SPIR-V. */
extern "C" uint32_t *vka_spv_img_retype(const uint32_t *,size_t,uint32_t,uint64_t,uint64_t,size_t *,char *,size_t);
extern "C" int mc7_p37_retype(const uint32_t *words,size_t n,uint64_t um,uint64_t sm,uint32_t **out,size_t *out_n){
    *out=nullptr; *out_n=0;
    if(!words||n<5||n>65536||words[0]!=0x07230203u||words[3]<1||words[3]>65536||!(um|sm)||(um&sm))return 0;
    try {
        spvtools::SpirvTools val(SPV_ENV_VULKAN_1_3);
        if(!val.Validate(words,n))return 0;
        const auto b=words[3];
        std::vector<uint32_t> set(b,~0u),binding(b,~0u),ptr(b),combined(b),dim(b,~0u),sampled(b),var(b);
        for(size_t i=5;i<n;){
            const auto *p=words+i; unsigned len=p[0]>>16,op=p[0]&65535u;
            if(!len||len>n-i)return 0;
            if(op==71&&len>=4&&p[1]<b){if(p[2]==33)binding[p[1]]=p[3];if(p[2]==34)set[p[1]]=p[3];}
            if(op==25&&len>=9&&p[1]<b){dim[p[1]]=p[3];sampled[p[1]]=p[7];}
            if(op==27&&len==3&&p[1]<b)combined[p[1]]=p[2];
            if(op==32&&len==4&&p[1]<b&&p[2]==0)ptr[p[1]]=p[3];
            if(op==59&&len>=4&&p[2]<b&&p[3]==0)var[p[2]]=p[1];
            i+=len;
        }
        uint64_t found=0;
        for(uint32_t id=1;id<b;id++){
            if(set[id]!=0||binding[id]>=64||!(((um|sm)>>binding[id])&1))continue;
            if(!var[id]||var[id]>=b)return 0;
            uint32_t t=ptr[var[id]];
            if(!t||t>=b)return 0;
            if(combined[t])t=combined[t];
            if(!t||t>=b||dim[t]!=5||sampled[t]!=1)return 0;
            found|=UINT64_C(1)<<binding[id];
        }
        if(found!=(um|sm))return 0;
        char err[256]={};
        size_t nn=0; uint32_t *p=vka_spv_img_retype(words,n,0,um,sm,&nn,err,sizeof(err));
        if(!p)return 0;
        if(!val.Validate(p,nn)){std::free(p);return 0;}
        *out=p;*out_n=nn;return 1;
    }catch(const std::bad_alloc&){return 0;}
}
