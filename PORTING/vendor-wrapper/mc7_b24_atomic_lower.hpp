/* SPDX-License-Identifier: GPL-3.0-or-later
 * B24: lower direct R32I/R32UI buffer-image atomic pointers to an SSBO alias.
 * This is a shader-side component, not a complete descriptor bridge.
 * The caller MUST bind the same byte range to the explicit alias binding,
 * validate the resulting SPIR-V and establish storage-buffer synchronization.
 * No shader is rewritten in the runtime until that contract is implemented.
 */
#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <initializer_list>
#include <unordered_map>

static bool mc7_b24_lower(const uint32_t *w,size_t n,uint32_t set_no,
                         uint32_t old_binding,uint32_t alias_binding,
                         std::vector<uint32_t>& out,unsigned& changed) {
    out.clear();changed=0;
    if(!w||n<5||n>4194304||w[0]!=0x07230203u||!w[3]||w[3]>1048576u||
       old_binding==alias_binding||w[1]<0x00010300u||w[1]>0x00010600u)return false;
    const uint32_t b=w[3],none=~0u;
    std::vector<uint32_t> sets(b,none),bindings(b,none),pt(b),var(b),image_scalar(b),
                          integer(b),image_format(b),ptr_class(b,none),constant(b,none);
    size_t first_type=0,first_fn=0;unsigned entries=0;bool model=false;
    for(size_t i=5;i<n;){
        const auto *p=w+i;unsigned l=p[0]>>16,o=p[0]&65535u;
        if(!l||l>n-i)return false;
        if(o==14&&l==3){if(p[1]!=0||p[2]!=1)return false;model=true;}
        if(o==15){if(l<4||++entries!=1||p[1]!=5)return false;}
        if(!first_type&&o>=19&&o<=39)first_type=i;
        if(!first_fn&&o==54)first_fn=i;
        if(o==71&&l>=4&&p[1]<b){
            if(p[2]==33)bindings[p[1]]=p[3];
            if(p[2]==34)sets[p[1]]=p[3];
        }
        if(o==21&&l==4&&p[1]<b&&p[2]==32)integer[p[1]]=p[3]?2:1;
        if(o==25&&l>=9&&p[1]<b&&p[2]<b&&p[3]==5&&p[4]==0&&p[5]==0&&p[6]==0&&p[7]==2&&(p[8]==24||p[8]==33)){
            image_scalar[p[1]]=p[2];image_format[p[1]]=p[8];
        }
        if(o==32&&l==4&&p[1]<b){pt[p[1]]=p[3];ptr_class[p[1]]=p[2];}
        if(o==59&&l==4&&p[2]<b&&p[3]==0)var[p[2]]=p[1];
        if(o==43&&l==4&&p[2]<b)constant[p[2]]=p[3];
        i+=l;
    }
    if(!model||entries!=1||!first_type||!first_fn)return false;
    uint32_t target=0,scalar=0;
    for(uint32_t i=1;i<b;i++)if(sets[i]==set_no){
        if(bindings[i]==alias_binding)return false;
        if(bindings[i]!=old_binding)continue;
        if(target||!var[i]||var[i]>=b||ptr_class[var[i]]!=0)return false;
        uint32_t t=pt[var[i]];
        if(!t||t>=b||!image_scalar[t])return false;
        scalar=image_scalar[t];
        if(!integer[scalar]||((image_format[t]==33)!=(integer[scalar]==1)))return false;
        target=i;
    }
    if(!target)return false;
    std::unordered_map<uint32_t,size_t> sites;
    for(size_t i=5;i<n;){
        const auto *p=w+i;unsigned l=p[0]>>16,o=p[0]&65535u;
        if(o==60&&l==6&&p[3]==target){
            if(p[1]>=b||ptr_class[p[1]]!=11||pt[p[1]]!=scalar||p[2]>=b||
               p[5]>=b||constant[p[5]]!=0)return false;
            sites.emplace(p[2],i);
        }
        /* No groups of decorations, pointer aliases, or Vulkan memory model
         * are accepted by this first implementation. */
        if(o==73||o==74||o==75)return false;
        if(o==71&&l>=3&&p[1]==target&&(p[2]==19||p[2]==21||p[2]==23||p[2]==24||p[2]==25))return false;
        i+=l;
    }
    if(sites.empty())return false;
    std::unordered_map<uint32_t,unsigned> uses;
    for(size_t i=5;i<n;){
        const auto *p=w+i;unsigned l=p[0]>>16,o=p[0]&65535u;
        if(o>=227&&o<=242){
            unsigned at=o==228?1:3,sem=o==228?3:5;
            if(l>at&&sites.count(p[at])){
                if(l<=sem||p[sem]>=b||constant[p[sem]]==none)return false;
                /* Existing ImageMemory semantics must not be reused for a
                 * StorageBuffer access. Refuse until memory-model lowering. */
                if(constant[p[sem]]&2048u)return false;
                if(o==230||o==231){if(l<=sem+1||p[sem+1]>=b||constant[p[sem+1]]==none||(constant[p[sem+1]]&2048u))return false;}
                uses[p[at]]++;
            }
        }
        if(o==224||o==225){
            unsigned at=o==224?3:2;
            if(l<=at||p[at]>=b||constant[p[at]]==none||(constant[p[at]]&2048u))return false;
        }
        i+=l;
    }
    for(const auto& x:sites)if(!uses.count(x.first))return false;
    uint32_t id=b,arr=id++,structure=id++,sp=id++,ep=0,zero=id++,alias=id++;
    for(uint32_t i=1;i<b;i++)if(ptr_class[i]==12&&pt[i]==scalar){ep=i;break;}
    bool new_ep=!ep;if(new_ep)ep=id++;
    std::vector<uint32_t> v(w,w+5);
    auto emit=[&](uint32_t op,std::initializer_list<uint32_t> a){
        v.push_back((uint32_t(a.size()+1)<<16)|op);v.insert(v.end(),a.begin(),a.end());
    };
    v[3]=id;
    for(size_t i=5;i<n;){
        const auto *p=w+i;unsigned l=p[0]>>16,o=p[0]&65535u;
        if(i==first_type){
            emit(71,{arr,6,4}); // ArrayStride
            emit(71,{structure,2}); // Block
            emit(72,{structure,0,35,0}); // Offset
            emit(71,{alias,34,set_no});emit(71,{alias,33,alias_binding});
            emit(71,{alias,20}); // Aliased
        }
        if(i==first_fn){
            emit(29,{arr,scalar});emit(30,{structure,arr});
            emit(32,{sp,12,structure});if(new_ep)emit(32,{ep,12,scalar});
            emit(43,{scalar,zero,0});emit(59,{sp,alias,12});
        }
        if(o==15&&w[1]>=0x00010400u){
            v.push_back(((l+1u)<<16)|o);v.insert(v.end(),p+1,p+l);v.push_back(alias);
        }else if(o==60&&l==6&&sites.count(p[2])){
            emit(65,{ep,p[2],alias,zero,p[4]}); // OpAccessChain
        }else v.insert(v.end(),p,p+l);
        i+=l;
    }
    out.swap(v);changed=static_cast<unsigned>(sites.size());return true;
}
