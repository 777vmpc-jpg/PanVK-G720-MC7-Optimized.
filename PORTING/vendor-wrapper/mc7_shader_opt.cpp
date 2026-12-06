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


/* B02 Hogwarts: a hash-gated compute no-op, matching the effect of the
 * user's 18 tested replacement modules. Preserve original globals,
 * interfaces, specialization and execution modes. Keep the old body
 * unreachable, then remove dead functions only through the validator.
 * No change for any other shader or game. */
extern "C" int mc7_hogwarts_empty_compute(const uint32_t *w,size_t n,uint32_t **out,size_t *out_n){
    *out=nullptr;*out_n=0;
    if(!w||n<5||n>4194304||w[0]!=0x07230203u||w[3]<1||w[3]>1048574u)return 0;
    try {
        uint32_t entry=0,void_type=0,fn_type=0;
        unsigned entries=0,found=0;
        for(size_t i=5;i<n;){
            const unsigned len=w[i]>>16,op=w[i]&65535u;
            if(!len||len>n-i)return 0;
            if(op==15){
                if(len<4||w[i+1]!=5||++entries!=1)return 0;
                entry=w[i+2];
            }
            i+=len;
        }
        if(entries!=1||!entry||entry>=w[3])return 0;
        for(size_t i=5;i<n;){
            const unsigned len=w[i]>>16,op=w[i]&65535u;
            if(op==54&&len==5&&w[i+2]==entry){
                if(++found!=1)return 0;
                void_type=w[i+1];fn_type=w[i+4];
            }
            i+=len;
        }
        if(found!=1||!void_type||!fn_type)return 0;
        bool is_void=false,is_void_fn=false;
        for(size_t i=5;i<n;){
            const unsigned len=w[i]>>16,op=w[i]&65535u;
            if(op==19&&len==2&&w[i+1]==void_type)is_void=true;
            if(op==33&&len==3&&w[i+1]==fn_type&&w[i+2]==void_type)is_void_fn=true;
            i+=len;
        }
        if(!is_void||!is_void_fn)return 0;
        std::vector<uint32_t> v(w,w+n);
        const uint32_t id=w[3],label=id+1;
        v[3]=id+2;
        for(size_t i=5;i<n;){
            const unsigned len=v[i]>>16,op=v[i]&65535u;
            if(op==15&&v[i+2]==entry)v[i+2]=id;
            if((op==16||op==331)&&len>=3&&v[i+1]==entry)v[i+1]=id;
            i+=len;
        }
        const uint32_t body[]={ (5u<<16)|54u,void_type,id,0,fn_type,
            (2u<<16)|248u,label,(1u<<16)|253u,(1u<<16)|56u };
        v.insert(v.end(),body,body+sizeof(body)/sizeof(body[0]));
        spvtools::SpirvTools val(SPV_ENV_VULKAN_1_3);
        if(!val.Validate(v))return 0;
        spvtools::Optimizer opt(SPV_ENV_VULKAN_1_3);
        opt.RegisterPass(spvtools::CreateEliminateDeadFunctionsPass());
        spvtools::OptimizerOptions options;
        options.set_preserve_bindings(true);
        options.set_preserve_spec_constants(true);
        options.set_run_validator(true);
        std::vector<uint32_t> trimmed;
        if(opt.Run(v.data(),v.size(),&trimmed,options)&&val.Validate(trimmed))v.swap(trimmed);
        auto *p=static_cast<uint32_t*>(std::malloc(v.size()*sizeof(uint32_t)));
        if(!p)return 0;
        std::memcpy(p,v.data(),v.size()*sizeof(uint32_t));
        *out=p;*out_n=v.size();return 1;
    }catch(const std::bad_alloc&){return 0;}
}


/* B04: preserve original Hogwarts lighting computations. Sanitize only the
 * float32 channels of the captured modules' image stores, including a
 * float4-to-integer4 bitcast used by the retyped buffer variant.
 * Test the IEEE exponent as integers, not OpIsNan (which the native
 * compiler may fold under its float mode). No subgroup or format spoofing.
 * Require every image store to match the observed shape; validate input
 * and output and refuse the whole rewrite on any unexpected instruction. */
extern "C" int mc7_hogwarts_finite_stores(const uint32_t *w,size_t n,uint32_t **out,size_t *out_n){
    *out=nullptr;*out_n=0;
    if(!w||n<5||n>4194304||w[0]!=0x07230203u||!w[3]||w[3]>1048576)return 0;
    try {
        spvtools::SpirvTools val(SPV_ENV_VULKAN_1_3);
        if(!val.Validate(w,n))return 0;
        uint32_t bound=w[3],id=bound,u=0,b=0,f=0,uv=0,bv=0,fv=0;
        unsigned entries=0,stores=0;
        size_t first_fn=0;
        std::vector<uint32_t> type(bound),source(bound),vbase(bound),vlen(bound),intwidth(bound);
        for(size_t i=5;i<n;){
            const auto *p=w+i;unsigned len=p[0]>>16,op=p[0]&65535u;
            if(!len||len>n-i)return 0;
            if(op==15){if(len<4||p[1]!=5||++entries!=1)return 0;}
            if(op==20&&len==2)b=p[1];
            if(op==21&&len==4&&p[1]<bound){intwidth[p[1]]=p[2];if(p[2]==32&&p[3]==0)u=p[1];}
            if(op==22&&len==3&&p[2]==32)f=p[1];
            if(op==23&&len==4&&p[1]<bound){vbase[p[1]]=p[2];vlen[p[1]]=p[3];}
            if((op==80||op==124)&&len>=4&&p[2]<bound){
                type[p[2]]=p[1];if(op==124&&len==4)source[p[2]]=p[3];
            }
            if(op==54&&!first_fn)first_fn=i;
            if(op==99)++stores;
            i+=len;
        }
        if(entries!=1||!first_fn||!u||!f||!b||stores<1||stores>4)return 0;
        for(uint32_t k=1;k<bound;k++)if(vlen[k]==4){
            if(vbase[k]==u)uv=k;
            if(vbase[k]==f)fv=k;
            if(vbase[k]==b)bv=k;
        }
        if(!fv)return 0;
        std::vector<uint32_t> decl,res(w,w+5);
        auto emit=[](std::vector<uint32_t>& v,uint32_t op,std::initializer_list<uint32_t> a){
            v.push_back((uint32_t(a.size()+1)<<16)|op);v.insert(v.end(),a.begin(),a.end());
        };
        if(!uv){uv=id++;emit(decl,23,{uv,u,4});}
        if(!bv){bv=id++;emit(decl,23,{bv,b,4});}
        uint32_t mask=id++,m4=id++,z=id++,z4=id++;
        emit(decl,43,{u,mask,0x7f800000u});
        emit(decl,44,{uv,m4,mask,mask,mask,mask});
        emit(decl,43,{u,z,0});
        emit(decl,44,{uv,z4,z,z,z,z});
        for(size_t i=5;i<n;){
            const auto *p=w+i;unsigned len=p[0]>>16,op=p[0]&65535u;
            if(i==first_fn)res.insert(res.end(),decl.begin(),decl.end());
            if(op==99){
                if(len<4||p[3]>=bound)return 0;
                uint32_t t=type[p[3]];
                if(!t||t>=bound||vlen[t]!=4)return 0;
                bool isfloat=vbase[t]==f;
                uint32_t from=source[p[3]];
                if(!isfloat&&(!vbase[t]||vbase[t]>=bound||intwidth[vbase[t]]!=32||
                   !from||from>=bound||type[from]!=fv))return 0;
                uint32_t bits=p[3];
                if(t!=uv){bits=id++;emit(res,124,{uv,bits,p[3]});}
                uint32_t exp=id++,bad=id++,safe=id++;
                emit(res,199,{uv,exp,bits,m4});
                emit(res,170,{bv,bad,exp,m4});
                emit(res,169,{uv,safe,bad,z4,bits});
                uint32_t tex=safe;
                if(t!=uv){tex=id++;emit(res,124,{t,tex,safe});}
                size_t at=res.size();res.insert(res.end(),p,p+len);res[at+3]=tex;
            }else res.insert(res.end(),p,p+len);
            i+=len;
        }
        res[3]=id;
        if(!val.Validate(res))return 0;
        auto *copy=static_cast<uint32_t*>(std::malloc(res.size()*sizeof(uint32_t)));
        if(!copy)return 0;
        std::memcpy(copy,res.data(),res.size()*sizeof(uint32_t));
        *out=copy;*out_n=res.size();return static_cast<int>(stores);
    }catch(const std::bad_alloc&){return 0;}
}


/* B11: exact two captured fragment modules, not the eighteen compute
 * modules. Guard zero/subnormal/nonfinite denominators and invalid
 * inverse square root inputs before arithmetic; check output scalar bits
 * independently of floating point fast math. Preserve all valid FP16
 * representable results and the original shader interfaces.
 * Neutral encoded normal 0.5 for invalid RGB in pass A; zero otherwise.
 * Input and output validated by SPIRV-Tools; fail closed. */
extern "C" int mc7_hogwarts_solar_math(const uint32_t *w,size_t n,uint32_t **out,size_t *out_n){
    *out=nullptr;*out_n=0;
    if(!w||(n!=2779&&n!=913)||w[0]!=0x07230203u)return 0;
    uint64_t h=1469598103934665603ull;
    const auto *bytes=reinterpret_cast<const unsigned char*>(w);
    for(size_t i=0;i<n*4;i++){h^=bytes[i];h*=1099511628211ull;}
    const bool a=h==UINT64_C(0xd08c9cff9f506395)&&n==2779;
    if(!a&&(h!=UINT64_C(0x14422fd791b24640)||n!=913))return 0;
    try {
        spvtools::SpirvTools val(SPV_ENV_VULKAN_1_3);
        if(!val.Validate(w,n))return 0;
        const uint32_t u=1,f=4,b=a?148:167,one=a?719:141,zero=a?473:165;
        uint32_t id=w[3];
        std::vector<uint32_t> decl,res(w,w+5);
        auto emit=[](std::vector<uint32_t>& v,uint32_t op,std::initializer_list<uint32_t> args){
            v.push_back((uint32_t(args.size()+1)<<16)|op);v.insert(v.end(),args.begin(),args.end());
        };
        auto uc=[&](uint32_t x){uint32_t t=id++;emit(decl,43,{u,t,x});return t;};
        const uint32_t mask=uc(0x7fffffffu),small=uc(0x00800000u),inf=uc(0x7f800000u),
            sign=uc(0x80000000u),maxhalf=uc(0x477fe000u);
        unsigned divisions=0,roots=0,stores=0;bool inserted=false;
        for(size_t i=5;i<n;){
            const uint32_t *p=w+i;unsigned len=p[0]>>16,op=p[0]&65535u;
            if(!len||len>n-i)return 0;
            if(op==54&&!inserted){res.insert(res.end(),decl.begin(),decl.end());inserted=true;}
            const bool div=op==136&&len==5&&p[1]==f;
            const bool root=a&&op==12&&len==6&&p[1]==f&&p[3]==386&&p[4]==32;
            if(div||root){
                uint32_t operand=p[div?4:5],bits=id++,mag=id++,low=id++,high=id++,bad=id++;
                emit(res,124,{u,bits,operand});
                emit(res,199,{u,mag,bits,mask});
                emit(res,176,{b,low,mag,small}); // unsigned less than
                emit(res,174,{b,high,mag,inf});
                emit(res,166,{b,bad,low,high});
                if(root){
                    uint32_t neg=id++,any=id++;
                    emit(res,174,{b,neg,bits,sign});
                    emit(res,166,{b,any,bad,neg});bad=any;
                }
                uint32_t safe=id++,raw=id++;
                emit(res,169,{f,safe,bad,one,operand});
                if(div){emit(res,136,{f,raw,p[3],safe});divisions++;}
                else {emit(res,12,{f,raw,p[3],p[4],safe});roots++;}
                emit(res,169,{f,p[2],bad,zero,raw});
            }else if(op==62&&len==3&&((a&&(p[1]==1011||p[1]==1013||p[1]==1015||p[1]==1017))||
                         (!a&&(p[1]==217||p[1]==219||p[1]==220||p[1]==221)))){
                uint32_t bits=id++,mag=id++,bad=id++,over=id++,sg=id++,capbits=id++,cap=id++,limited=id++,safe=id++;
                emit(res,124,{u,bits,p[2]});
                emit(res,199,{u,mag,bits,mask});
                emit(res,174,{b,bad,mag,inf});
                emit(res,172,{b,over,mag,maxhalf});
                emit(res,199,{u,sg,bits,sign});
                emit(res,197,{u,capbits,sg,maxhalf});
                emit(res,124,{f,cap,capbits});
                emit(res,169,{f,limited,over,cap,p[2]});
                uint32_t fallback=a&&p[1]!=1017?400:zero;
                emit(res,169,{f,safe,bad,fallback,limited});
                emit(res,62,{p[1],safe});stores++;
            }else res.insert(res.end(),p,p+len);
            i+=len;
        }
        if(!inserted||divisions!=(a?7u:5u)||roots!=(a?1u:0u)||stores!=4)return 0;
        res[3]=id;
        if(!val.Validate(res))return 0;
        auto *copy=static_cast<uint32_t*>(std::malloc(res.size()*4));
        if(!copy)return 0;
        std::memcpy(copy,res.data(),res.size()*4);
        *out=copy;*out_n=res.size();return static_cast<int>(divisions+roots+stores);
    }catch(const std::bad_alloc&){return 0;}
}


/* B14 experimental: exact base variant of the captured 80x51 lighting
 * fragment. Guard only Log2 and InverseSqrt domain errors. Leave positive
 * normal finite values unchanged and keep pre-existing NaN/Inf observable.
 * Negative and zero/subnormal inputs are floored for Log2; for InverseSqrt
 * they yield zero. No output clamps, integer variant or other shader edits.
 * All candidates pass input/output validation before native creation. */
extern "C" int mc7_hogwarts_lowres_math(const uint32_t *w,size_t n,uint32_t **out,size_t *out_n){
    *out=nullptr;*out_n=0;
    if(!w||n!=13410||w[0]!=0x07230203u||w[3]>1048576u)return 0;
    uint64_t hash=1469598103934665603ull;
    const auto *bytes=reinterpret_cast<const unsigned char*>(w);
    for(size_t i=0;i<n*4;i++){hash^=bytes[i];hash*=1099511628211ull;}
    if(hash!=UINT64_C(0x11acb95cc9e7c3fd))return 0;
    try{
        spvtools::SpirvTools val(SPV_ENV_VULKAN_1_3);
        if(!val.Validate(w,n))return 0;
        constexpr uint32_t u=1,f=4,b=277,glsl=2629;
        uint32_t id=w[3];std::vector<uint32_t> decl,res(w,w+5);
        auto emit=[](std::vector<uint32_t>& v,uint32_t op,std::initializer_list<uint32_t> args){
            v.push_back((uint32_t(args.size()+1)<<16)|op);v.insert(v.end(),args.begin(),args.end());
        };
        auto constant=[&](uint32_t t,uint32_t x){uint32_t v=id++;emit(decl,43,{t,v,x});return v;};
        const uint32_t mask=constant(u,0x7fffffffu),small=constant(u,0x00800000u),
            inf=constant(u,0x7f800000u),sign=constant(u,0x80000000u),
            floor=constant(f,0x00800000u),one=constant(f,0x3f800000u),zero=constant(f,0);
        bool inserted=false;unsigned logs=0,roots=0;
        for(size_t i=5;i<n;){
            const uint32_t *p=w+i;unsigned len=p[0]>>16,op=p[0]&65535u;
            if(!len||len>n-i)return 0;
            if(op==54&&!inserted){res.insert(res.end(),decl.begin(),decl.end());inserted=true;}
            if(op==12&&len==6&&p[1]==f&&p[3]==glsl&&(p[4]==30||p[4]==32)){
                if(!inserted)return 0;
                const bool root=p[4]==32;
                const uint32_t bits=id++,mag=id++,low=id++,neg=id++,finite=id++,bad0=id++,bad=id++,safe=id++;
                emit(res,124,{u,bits,p[5]});
                emit(res,199,{u,mag,bits,mask});
                emit(res,176,{b,low,mag,small});
                emit(res,174,{b,neg,bits,sign});
                emit(res,176,{b,finite,mag,inf});
                emit(res,166,{b,bad0,low,neg});
                emit(res,167,{b,bad,bad0,finite});
                emit(res,169,{f,safe,bad,root?one:floor,p[5]});
                if(root){
                    uint32_t raw=id++;
                    emit(res,12,{f,raw,glsl,32,safe});
                    emit(res,169,{f,p[2],bad,zero,raw});
                    roots++;
                }else{
                    emit(res,12,{f,p[2],glsl,30,safe});
                    logs++;
                }
            }else res.insert(res.end(),p,p+len);
            i+=len;
        }
        if(!inserted||logs!=9||roots!=4)return 0;
        res[3]=id;
        if(!val.Validate(res))return 0;
        auto *copy=static_cast<uint32_t*>(std::malloc(res.size()*4));
        if(!copy)return 0;
        std::memcpy(copy,res.data(),res.size()*4);
        *out=copy;*out_n=res.size();return int(logs+roots);
    }catch(const std::bad_alloc&){return 0;}
}
