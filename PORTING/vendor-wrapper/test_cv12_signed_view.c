/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_cv12_signed_view.h"
#include <assert.h>
#include <math.h>
int main(void){
    struct cv12_signed_view p;
    VkComponentMapping id={0,0,0,0};
    const float physical[4]={0.25f,0.9f,0.7f,0.875f};
    float v[4];
    assert(cv12_signed_view_plan(VK_FORMAT_BC4_SNORM_BLOCK,id,&p));
    cv12_signed_view_restore(&p,physical,v);
    assert(v[0]==-0.5f&&v[1]==0&&v[2]==0&&v[3]==1);
    assert(cv12_signed_view_plan(VK_FORMAT_BC5_SNORM_BLOCK,id,&p));
    cv12_signed_view_restore(&p,physical,v);
    assert(v[0]==-0.5f&&v[1]==0.75f&&v[2]==0&&v[3]==1);
    VkComponentMapping sw={VK_COMPONENT_SWIZZLE_G,VK_COMPONENT_SWIZZLE_R,VK_COMPONENT_SWIZZLE_ONE,VK_COMPONENT_SWIZZLE_ZERO};
    assert(cv12_signed_view_plan(VK_FORMAT_BC5_SNORM_BLOCK,sw,&p));
    cv12_signed_view_restore(&p,physical,v);
    assert(v[0]==0.75f&&v[1]==-0.5f&&v[2]==1&&v[3]==0);
    assert(!cv12_signed_view_plan(VK_FORMAT_BC5_UNORM_BLOCK,id,&p));
    for(unsigned fmt=0;fmt<2;fmt++)for(unsigned swz=0;swz<=6;swz++){
        VkComponentMapping m={(VkComponentSwizzle)swz,(VkComponentSwizzle)swz,(VkComponentSwizzle)swz,(VkComponentSwizzle)swz};
        assert(cv12_signed_view_plan(fmt?VK_FORMAT_BC5_SNORM_BLOCK:VK_FORMAT_BC4_SNORM_BLOCK,m,&p));
        cv12_signed_view_restore(&p,physical,v);
        for(unsigned i=0;i<4;i++){
            float expected=0;
            unsigned l=swz==0?i:swz>=3?swz-3:4;
            if(swz==2||l==3)expected=1;
            else if(l==0)expected=-0.5f;
            else if(l==1&&fmt)expected=0.75f;
            assert(fabsf(v[i]-expected)<1e-6f);
        }
    }
    assert(cv12_dual_hdr_sampler_ok(VK_SAMPLER_REDUCTION_MODE_WEIGHTED_AVERAGE,false,true));
    assert(!cv12_dual_hdr_sampler_ok(VK_SAMPLER_REDUCTION_MODE_MIN,false,true));
    assert(!cv12_dual_hdr_sampler_ok(VK_SAMPLER_REDUCTION_MODE_MAX,false,true));
    assert(!cv12_dual_hdr_sampler_ok(VK_SAMPLER_REDUCTION_MODE_WEIGHTED_AVERAGE,true,true));
    assert(!cv12_dual_hdr_sampler_ok(VK_SAMPLER_REDUCTION_MODE_WEIGHTED_AVERAGE,false,false));
    struct cv12_plane_view pair;
    const float first[4]={0.25f,2.0f,4.0f,0.0f};
    const float second[4]={0.875f,3.0f,1.0f,0.0f};
    assert(cv12_plane_view_plan(VK_FORMAT_BC5_SNORM_BLOCK,id,&pair));
    cv12_plane_view_restore(&pair,first,second,v);
    assert(v[0]==-0.5f&&v[1]==0.75f&&v[2]==0&&v[3]==1);
    assert(cv12_plane_view_plan(VK_FORMAT_BC6H_SFLOAT_BLOCK,id,&pair));
    cv12_plane_view_restore(&pair,first,second,v);
    assert(v[0]==-0.625f&&v[1]==-1&&v[2]==3&&v[3]==1);
    assert(cv12_plane_view_plan(VK_FORMAT_BC6H_SFLOAT_BLOCK,sw,&pair));
    cv12_plane_view_restore(&pair,first,second,v);
    assert(v[0]==-1&&v[1]==-0.625f&&v[2]==1&&v[3]==0);
    assert(!cv12_plane_view_plan(VK_FORMAT_BC6H_UFLOAT_BLOCK,id,&pair));
    assert(!cv12_plane_view_plan(VK_FORMAT_BC5_SNORM_BLOCK,id,0));
    assert(cv12_plane_sampler_ok(VK_SAMPLER_REDUCTION_MODE_WEIGHTED_AVERAGE,false,true,true));
    assert(!cv12_plane_sampler_ok(VK_SAMPLER_REDUCTION_MODE_WEIGHTED_AVERAGE,false,true,false));
    assert(!cv12_plane_sampler_ok(VK_SAMPLER_REDUCTION_MODE_MIN,false,true,true));
    struct cv12_scalar_view scalar;
    const float samples[6]={2,5,1,3,1,4};
    assert(cv12_scalar_view_plan(VK_FORMAT_BC6H_SFLOAT_BLOCK,id,&scalar));
    cv12_scalar_restore(&scalar,samples,v);
    assert(v[0]==-1&&v[1]==4&&v[2]==-3&&v[3]==1);
    assert(cv12_scalar_view_plan(VK_FORMAT_BC6H_SFLOAT_BLOCK,sw,&scalar));
    cv12_scalar_restore(&scalar,samples,v);
    assert(v[0]==4&&v[1]==-1&&v[2]==1&&v[3]==0);
    const float gathers[6][4]={{2,3,4,5},{5,6,7,8},{1,1,1,1},
        {3,2,1,0},{1,2,3,4},{4,4,4,4}};
    assert(cv12_scalar_gather(&scalar,1,gathers,v));
    assert(v[0]==-1&&v[1]==1&&v[2]==3&&v[3]==5);
    assert(cv12_scalar_gather(&scalar,2,gathers,v));
    assert(v[0]==1&&v[1]==1&&v[2]==1&&v[3]==1);
    assert(!cv12_scalar_gather(&scalar,4,gathers,v));
    assert(cv12_scalar_view_plan(VK_FORMAT_BC6H_UFLOAT_BLOCK,id,&scalar));
    cv12_scalar_restore(&scalar,samples,v);
    assert(v[0]==2&&v[1]==5&&v[2]==1&&v[3]==1);
    uint64_t bytes=0;
    assert(cv12_scalar_payload((VkExtent3D){4,4,1},1,1,3,&bytes)&&bytes==48);
    assert(cv12_scalar_payload((VkExtent3D){5,5,1},3,2,6,&bytes)&&bytes==1152);
    assert(!cv12_scalar_payload((VkExtent3D){UINT32_MAX,UINT32_MAX,UINT32_MAX},1,1,6,&bytes));
    assert(!cv12_scalar_payload((VkExtent3D){4,4,1},0,1,6,&bytes));
    return 0;
}
