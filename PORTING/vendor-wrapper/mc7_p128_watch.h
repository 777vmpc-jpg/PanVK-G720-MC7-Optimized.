/* SPDX-License-Identifier: GPL-3.0-or-later
 * P128 (118.40.202): who reads FC 27's picture without the interface? Counted, nothing is changed.
 *
 * Every frame the game puts the scene through its colour table twice: into an 8-bit picture of its own (ab2b6579dacf38a0, 1.1 ms of GPU at 1080p) and then again, from
 * the scene's light, together with the interface (6c1b070417bfd32e). If nobody reads the first in play it is work for nothing; if a replay's wipe or a paused
 * match does, a picture left out would show. In one frame of 16, from that draw to the next one: how often its image is a texture, a target again, or copied from.
 * Included by mc7_p111_overlap.h, which sees the commands. MC7_FC_WATCH=0 off (P129 with it). */
#ifndef MC7_P128_WATCH_H
#define MC7_P128_WATCH_H
enum { P128_EARLY=64,P128_IMGS=4 };                                    /* a pipeline's flag beside P111's; images it was seen to draw into */
enum { P128_PUSH,P128_SET,P128_TARGET,P128_COPY,P128_KINDS };
static _Atomic uint64_t p128_img[P128_IMGS];static atomic_uint p128_frames,p128_seen[P128_KINDS],p128_windows,p128_read_in;static atomic_bool p128_look;
static bool p128_on(void){static atomic_int on=-1;int v=atomic_load_explicit(&on,memory_order_relaxed);
    if(v<0){const char *e=getenv("MC7_FC_WATCH");v=!(e&&!strcmp(e,"0"));atomic_store(&on,v);}
    return v;}
/* The module: a pixel shader that reads two pictures by level 0, one of them a 3D table, and of about its length (P127, P112 and P126 make it longer; those with the interface read three). */
static bool p128_module(const uint32_t *w,size_t n){
    if(n<3400||n>5200||!p128_on())return false;
    uint32_t img=0,tab=0,reads=0,sets=0;
    for(size_t i=5;i<n;i+=w[i]>>16){
        const uint32_t op=w[i]&0xffffu,len=w[i]>>16;if(!len||i+len>n)return false;
        if(op==25&&len==9){if(w[i+3]==2)tab++;else if(w[i+3]==1)img++;}
        else if(op==88)reads++;
        else if(op==71&&len==4&&w[i+2]==33)sets|=w[i+3]>=256&&w[i+3]<280?1u<<(w[i+3]-256):1u<<31;
        else if(op==87||op==95||op==98||op==99)return false;
    }
    return tab==1&&img==1&&reads==2&&sets==0x1fu;
}
static void p128_say(unsigned frames){
    P111_LOG("P128 FC picture without the interface: drawn %u times; in %u frames looked at it was read in %u (as a texture %u times, drawn into again %u, copied from %u); put into descriptor sets %u times",frames,
        atomic_load(&p128_windows),atomic_load(&p128_read_in),atomic_load(&p128_seen[P128_PUSH]),atomic_load(&p128_seen[P128_TARGET]),atomic_load(&p128_seen[P128_COPY]),atomic_load(&p128_seen[P128_SET]));
}
static bool p128_image(uint64_t img,unsigned kind){                      /* one of them, while it is looked at? */
    if(!img||(kind!=P128_SET&&!atomic_load_explicit(&p128_look,memory_order_relaxed)))return false;
    for(unsigned i=0;i<P128_IMGS;i++)if(atomic_load_explicit(&p128_img[i],memory_order_relaxed)==img){
        atomic_fetch_add_explicit(&p128_seen[kind],1,memory_order_relaxed);return true;}
    return false;
}
static void p128_writes(uint32_t n,const VkWriteDescriptorSet *w,unsigned kind){
    if(!w||(kind==P128_SET?!atomic_load_explicit(&p128_img[0],memory_order_relaxed):!atomic_load_explicit(&p128_look,memory_order_relaxed)))return;
    for(uint32_t k=0;k<n;k++)if(w[k].pImageInfo&&(w[k].descriptorType==VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER||w[k].descriptorType==VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE||w[k].descriptorType==VK_DESCRIPTOR_TYPE_STORAGE_IMAGE))
        for(uint32_t e=0;e<w[k].descriptorCount;e++){uint64_t im=0;if(p111_get(&p111_views,P111_U(w[k].pImageInfo[e].imageView),&im))(void)p128_image(im,kind);}
}
/* The draw itself, its pass's first target; own: that pass was begun while the last frame was looked at and counted as a target again. */
static void p128_drawn(uint64_t img,bool own){
    if(!img)return;
    if(atomic_load(&p128_look)){
        atomic_store(&p128_look,false);
        const unsigned t=atomic_load(&p128_seen[P128_TARGET]);
        if(own&&t)atomic_store(&p128_seen[P128_TARGET],t-1);
        static unsigned was;const unsigned now=atomic_load(&p128_seen[P128_PUSH])+atomic_load(&p128_seen[P128_TARGET])+atomic_load(&p128_seen[P128_COPY]);
        if(now!=was)atomic_fetch_add(&p128_read_in,1);
        was=now;atomic_fetch_add(&p128_windows,1);
    }
    for(unsigned i=0;i<P128_IMGS;i++){uint64_t was=0;if(atomic_load(&p128_img[i])==img||atomic_compare_exchange_strong(&p128_img[i],&was,img))break;}
    const unsigned f=atomic_fetch_add(&p128_frames,1)+1;
    if(f==240||!(f%3000))p128_say(f);
    if(!(f&15u))atomic_store(&p128_look,true);
}
#endif
