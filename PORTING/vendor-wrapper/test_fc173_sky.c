/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mc7_fc173_sky.h"
int main(void){
    VkFormat f=VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    VkImageUsageFlags use=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_STORAGE_BIT;
    VkImageCreateFlags flags=VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT|VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
    VkExtent3D d={128,128,1};
    assert(fc173_sky_image(f,VK_IMAGE_TYPE_2D,d,6,6,use,flags));
    assert(!fc173_sky_image(VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_TYPE_2D,d,6,6,use,flags));
    assert(!fc173_sky_image(f,VK_IMAGE_TYPE_2D,(VkExtent3D){256,256,1},6,6,use,flags));
    assert(!fc173_sky_image(f,VK_IMAGE_TYPE_2D,d,7,6,use,flags));
    assert(!fc173_sky_image(f,VK_IMAGE_TYPE_2D,d,6,12,use,flags));
    assert(!fc173_sky_image(f,VK_IMAGE_TYPE_2D,d,6,6,VK_IMAGE_USAGE_STORAGE_BIT,flags));
    assert(!fc173_sky_image(f,VK_IMAGE_TYPE_2D,d,6,6,use,0));
    VkImageViewCreateInfo v={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .viewType=VK_IMAGE_VIEW_TYPE_CUBE_ARRAY,.format=f,
        .components={VK_COMPONENT_SWIZZLE_IDENTITY,VK_COMPONENT_SWIZZLE_IDENTITY,VK_COMPONENT_SWIZZLE_IDENTITY,VK_COMPONENT_SWIZZLE_ONE},
        .subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,6,0,6}};
    VkImageViewCreateInfo o;VkImageViewUsageCreateInfo u;
    assert(fc173_sky_make_view(&v,&o,&u));
    assert(o.pNext==&u&&u.usage==VK_IMAGE_USAGE_SAMPLED_BIT);
    assert(o.components.r==VK_COMPONENT_SWIZZLE_ZERO&&o.components.g==VK_COMPONENT_SWIZZLE_ZERO&&o.components.b==VK_COMPONENT_SWIZZLE_ZERO&&o.components.a==v.components.a);
    assert(!v.pNext&&v.components.r==VK_COMPONENT_SWIZZLE_IDENTITY);
    v.viewType=VK_IMAGE_VIEW_TYPE_CUBE;assert(fc173_sky_make_view(&v,&o,&u));
    v.subresourceRange.levelCount=1;assert(!fc173_sky_make_view(&v,&o,&u));
    v.subresourceRange.levelCount=6;v.viewType=VK_IMAGE_VIEW_TYPE_2D_ARRAY;assert(!fc173_sky_make_view(&v,&o,&u));
    v.viewType=VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;v.subresourceRange.baseMipLevel=1;assert(!fc173_sky_make_view(&v,&o,&u));
    v.subresourceRange.baseMipLevel=0;v.subresourceRange.levelCount=VK_REMAINING_MIP_LEVELS;v.subresourceRange.layerCount=VK_REMAINING_ARRAY_LAYERS;assert(fc173_sky_make_view(&v,&o,&u));
    VkImageViewUsageCreateInfo orig={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO,.usage=use};v.pNext=&orig;
    assert(fc173_sky_make_view(&v,&o,&u)&&u.usage==VK_IMAGE_USAGE_SAMPLED_BIT&&orig.usage==use);
    orig.usage=VK_IMAGE_USAGE_STORAGE_BIT;assert(!fc173_sky_make_view(&v,&o,&u));
    orig.usage=use;VkBaseInStructure other={.sType=VK_STRUCTURE_TYPE_SAMPLER_YCBCR_CONVERSION_INFO};orig.pNext=&other;assert(!fc173_sky_make_view(&v,&o,&u));
    puts("PASS only exact full HDR cube sampled view; RGB zero, alpha/other view state preserved, attachment/storage/unknown pNext rejected");
}
