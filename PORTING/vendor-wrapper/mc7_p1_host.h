#pragma once
#include <stdbool.h>
#include <strings.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
/* P25: reviewed 0.1.10 and 0.1.11 revisions; unknown hosts retain
 * native fallback. Version-sensitive command rewriting stays gated. */
/* 118.40.50: Peanut Mali GPT MC7 (dev.nxnative.peanutmali.mc7) is Peanuts
 * Native 0.1.11 with MaliPeanutGPT's Mali work: its own build commit counts
 * as 0.1.11 (663e598b3c93) for every reviewed-host gate. Set by the bridge
 * from the process name. */
static bool p1_mc7_host;
/* Track E proposes dev.peanuts.app. A package name is not a revision or
 * proof of a Core v2 ABI. Keep the new shell on real Vulkan capabilities,
 * not the old replay-specific environment and command hooks. */
static inline bool mc7_core2_candidate(const char *process){
    static const char pkg[]="dev.peanuts.app";
    return process&&!strncmp(process,pkg,sizeof(pkg)-1)&&
        (process[sizeof(pkg)-1]=='\0'||process[sizeof(pkg)-1]==':');
}
/* The exact 0.1.11 revision (or the Peanut Mali MC7 package that counts as it). */
static inline bool p1_is_0111_exact(const char *build){
    return (build&&!strcmp(build,"663e598b3c93"))||p1_mc7_host;
}
/* 118.40.117: Peanuts Native 0.2.0 ("2.0"), host revision 24f42e1b109d (seen
 * in the 115/116 logs). It takes the same profile as 0.1.11. Add the next
 * revision id here once its log is reviewed. */
static inline bool p1_host_20(const char *build){
    return build&&!strcmp(build,"24f42e1b109d");
}
/* 123-native021: admit the observed 0.2.1 revision to portable title
 * profiles only. Keep old revision-specific command hooks separate. */
static inline bool p1_host_021(const char *build){
    return build&&!strcmp(build,"8d8214e74b60");
}
/* 118.40.210: 0.2.2 and everything after it. Until 209 only the revisions named here were let in, so 0.2.3 (cd676cc6d68d) took all of FC 27's light and speed away
 * until the next build of this driver. 0.2.3 was compared with 0.2.2.1 file by file: the same shader library version and ABI (cbe3ef255d8a, 288a138fa7d1), the same 59
 * commands, every environment switch used here read as before, the renderer moved from dm/ to engine/ and little else. So a revision that is none of the releases before
 * 0.2.2 is taken for the newest one known. What could still differ looks for itself, and leaves the host as it is if it does not find what it knows: the functions
 * replaced in the host's library (their code is compared word for word, P108, P118), its imports (P78), the shader library (P144; a shader is only changed if its own
 * words are the known ones). MC7_HOST_NEW=0: a revision not named here runs without any of it, as before.
 * p1_host_0221 is this family (its name is from when it was one release); 0.2.2's Vulkan sources are those of 0.2.2.1. */
static inline bool p1_host_before_022(const char *build){
    static const char *const old[]={"0f4aecf611e7","adc1aea7b414","c9a89a14086d","0552f848679f","20d058a34b63","04cad56b9165","fd018617eb96","719d4f7b6ffd","6eb10e52955e","21d8242068b9",   /* 0.1.0 to 0.1.9 */
        "ee7947e016f6","e446caefbb24","663e598b3c93","24f42e1b109d","8d8214e74b60"};                                                                                                 /* 0.1.10, 0.1.11, 0.2.0, 0.2.1 */
    for(size_t i=0;i<sizeof old/sizeof *old;i++)if(!strncmp(build,old[i],12))return true;
    return false;
}
static inline bool p1_host_named(const char *build){                   /* 0.2.2, 0.2.2.1, 0.2.3 */
    return !strcmp(build,"7ee9f0c957e9")||!strcmp(build,"b208b0cc8ca4")||!strcmp(build,"cd676cc6d68d");
}
/* The app is a fork with a renderer of its own (set by the bridge from the process name): its revisions are not Peanuts Native's. */
static bool p1_fork_host;
static inline bool p1_host_newer(const char *build){
    if(!build||p1_mc7_host||p1_fork_host||p1_host_named(build))return false;
    const size_t n=strspn(build,"0123456789abcdef");                    /* git's 12 digits or more, "-dirty" or the like after them */
    if(n<12||n>40||(build[n]&&build[n]!='-'&&build[n]!='+')||p1_host_before_022(build))return false;
    const char *e=getenv("MC7_HOST_NEW");
    return !(e&&!strcmp(e,"0"));
}
static inline bool p1_host_0221(const char *build){
    return build&&(p1_host_named(build)||p1_host_newer(build));
}
static inline bool p1_host_022(const char *build){                     /* the same since 210 */
    return p1_host_0221(build);
}
static inline bool p1_host_portable(const char *build){
    return p1_host_021(build)||p1_host_022(build);
}
static inline bool p1_title(const char *id);
/* MaliPeanutGPT Community Preview 1: Hogwarts uses dynamic rendering
 * and GPU texel-buffer writeback ON; FC and Stray keep writeback OFF.
 * This selects the existing host operation, not the bridge's separate
 * non-atomic texel-buffer emulation. */
static inline bool mc7_mali_tbuf_writeback_default(bool hogwarts,bool ds2){
    return hogwarts||ds2;
}
/* P82: use the conservative invariant pass on the exact reviewed native
 * 0.2.2 family and two affected games only; Core-v2 owns its own module hook. */
/* P87: Sparking uses the original 114 BC decoder and shader behavior.
 * Keep the reviewed portable host ABI, independently of texture policy. */
static inline bool mc7_db114(void){return p1_title("/010035F022078000");}
/* P90 (118.40.144): Sparking! ZERO's textures back on the CV2 path (BC1/3/4/5 as ASTC 4x4, BC7 decoded to R8G8B8A8 with its sRGB twin, P89).
 * The 114 decoder (141-143) expands every BC to 32-bit texels: 4-8x the bytes the GPU reads, and the 141 DB log is GPU-bound (30-48 ms a frame).
 * The 134-140 texture damage was the refused BC7 twin list (P89 fixes it). MC7_DB_TEX114=1: the 114 decoder again. Shaders stay on the 114 profile. */
static inline bool mc7_db114_tex(void){const char *e=getenv("MC7_DB_TEX114");return mc7_db114()&&e&&!strcmp(e,"1");}
static inline bool mc7_cv2_texture_profile(const char *build){
    return p1_host_portable(build)&&!mc7_db114_tex();
}
static inline bool p82_position_profile(const char *build){
    return p1_host_022(build)&&(p1_title("/0100C49025D3E000")||p1_title("/010035F022078000"));
}
static inline bool p1_021_profile(const char *build){
    return p1_host_portable(build)&&(p1_title("/0100C49025D3E000")||
        p1_title("/0100F2C0115B6000")||p1_title("/0100F7E00C70E000")||
        p1_title("/010035F022078000"));
}
static inline bool p1_is_0111(const char *build){
    return p1_is_0111_exact(build)||p1_host_20(build)||p1_021_profile(build);
}
/* Same as the family; kept for the call sites added in 118.40.116. */
static inline bool p1_host_recognized(const char *build){
    return p1_is_0111(build);
}
static inline bool p1_title(const char *id){
    const char *temp=getenv("DM_TEMP");
    const char *p=temp?strstr(temp,id):NULL;
    return p&&(p[17]=='\0'||p[17]=='/');
}
/* P146 (118.40.211): the parts of this driver that know nothing of a game run in every game, not only in the two they were measured in. True on version 0.2.2 and later once the
 * path of the game's files names one (a folder of 16 hexadecimal digits); MC7_ALL_GAMES=0: the games each part names, as until 210. Which parts: the uses of it. Not among them is
 * what changes a picture or what a game may rely on: the light, P126 (buffer checks), P132 (anisotropy), P104 (images kept), P120 (passes joined). */
static inline bool mc7_every_game(const char *build){
    const char *e=getenv("MC7_ALL_GAMES"),*t=getenv("DM_TEMP");
    if(!t||(e&&!strcmp(e,"0"))||!p1_host_0221(build))return false;
    for(const char *p=strchr(t,'/');p;p=strchr(p+1,'/'))
        if(strspn(p+1,"0123456789ABCDEFabcdef")==16&&p[1]=='0'&&(p[17]=='\0'||p[17]=='/'))return true;
    return false;
}
/* B19: the official hotfix FC camera keeps its native aspect plan.
 * Only allow the pipeline-local background variant, never bake the
 * P62 heuristic into a module shared by HDR/data/replay passes.
 * This does not prove that an 8-bit target is a menu.
 * B22: back to the 114/B5 fill on the hotfix too (user: B5 light
 * about 80 % right, b19-b21 darker). The B19/B20 isolation is kept
 * only as an explicit diagnostic: MC7_FC_FILL_ISOLATE=1. */
static inline bool mc7_b19_menu_variant_only(const char *host){
    const char *e=getenv("MC7_FC_FILL_ISOLATE");
    return e&&!strcmp(e,"1")&&p1_host_0221(host)&&p1_title("/0100C49025D3E000");
}
/* W5: the exact Witcher 3 / stock 0.2.1 path observed in the 06:52 log.
 * Restore native projection and atomic semantics for comparison. The game
 * keeps its own resolution, HDR values and framebuffer compatibility.
 * This is a diagnostic profile, not a proven lighting fix. */
static inline bool mc7_w5_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W5");
    return p1_host_portable(build)&&p1_title("/01003D100E9C6000")&&
        (!opt||strcmp(opt,"0"));
}
/* Exact 4.04b pack used in the screen-space pass audit. */
static inline bool mc7_witcher_wide(void){
    const char *id=getenv("PN_BUILD_ID");
    return id&&mc7_w5_witcher(getenv("DM_BUILD_COMMIT"))&&
        !strncasecmp(id,"4bc4a8a814fd46a4831b3aa8e689886b",32);
}
/* W6: reuse tested P66/P40 float controls, only for the observed stock
 * Witcher host. Independent switches remain available for diagnostics. */
static inline bool mc7_w6_witcher(const char *build){
    const char *opt=getenv("MC7_WITCHER_W6");
    return mc7_w5_witcher(build)&&(!opt||strcmp(opt,"0"));
}
/* B2: smaller search slices for the exact FC host; dirty copy replay
 * and two independent confirmations are not changed. */
/* B5: FC exact host: use stock deswizzle worker count and threshold
 * for loading/cutscene A/B. No dropped mips, no skipped draws. */
static inline bool mc7_b5_fc_upload(const char *build){
    return p1_host_portable(build)&&p1_title("/0100C49025D3E000");
}
static inline unsigned mc7_b2_tm_budget(const char *build){
    return p1_host_portable(build)&&p1_title("/0100C49025D3E000")?1500u:3000u;
}
/* POSIX-only configuration: shader tests compile in strict ISO C11 and
 * need only the pure title/revision predicate above. */
#if defined(_GNU_SOURCE) || (defined(_POSIX_C_SOURCE) && _POSIX_C_SOURCE >= 200112L)
/* P92: 143 DB trace: 2.98-second replay stall, 5476 major faults,
 * 697 MiB written into file backing; only 4-12 MiB live at steady state.
 * Keep the host pressure protections, select shader-only backing when the
 * compressed path is enabled and there is sufficient free RAM at startup.
 * Use the host's native GPU-written texel/storage visibility, DB only.
 * Explicit switches win. FC 114 crowd settings are untouched. */
static inline bool mc7_db_gpu_visibility(const char *build){
    const char *off=getenv("MC7_DB_P92");
    if(!p1_host_0221(build)||!mc7_db114()||(off&&!strcmp(off,"0")))return false;
    const char *tgw=getenv("MC7_TBUF_GW");
    const char *selected=tgw&&*tgw?tgw:"1";
    setenv("DM_VK_TBUF_GW",selected,1);
    if(!strcmp(selected,"1"))setenv("DM_VK_SB_GW","1",0);
    return true;
}
static inline bool mc7_p92_db_defaults(const char *build,unsigned avail){
    if(!mc7_db_gpu_visibility(build))return false;
    const char *back=getenv("MC7_DB_FILEBACK_KINDS");
    if(back&&*back)setenv("DM_MEM_FILEBACK_KINDS",back,1);
    else{
        /* P164 (118.40.223): the shader-code pools are not moved to a file. The host does it to save RAM on a phone under 9 GiB. In the 221 run the game made 1451
         * such pools; each was copied to the file when it was made (8 ms on the game's thread, 660 of them in the first minute), the GPU then needed nearly all, which
         * copied them back out, and 4 MiB were left in the file. The host's own note on another Dragon Ball game says the same and leaves it off on bigger phones.
         * What the launcher's RAM saver does with big texture pools stays when little memory is free. */
        const char *prev=getenv("DM_MEM_FILEBACK_KINDS");
        if(prev&&strstr(prev,"texture")&&(avail<2560u||mc7_db114_tex()))setenv("DM_MEM_FILEBACK_KINDS","texture",1);
        else setenv("DM_MEM_FILEBACK","0",1);
    }
    /* 187, from 163: smaller draw chunks and encoder batches, and no P94 FP32 variants for this title (some fail validation on b208).
     * 193: 128 draws instead of 256 (the host's own value is 150). The game waits for the end of each frame, and the GPU got its first work only after 256 draws
     * were recorded: in the 192 run a frame took 44 ms from its first command to its end on the GPU, of which the GPU worked 27. */
    setenv("DM_VK_CHUNK","128",0);
    setenv("MC7_TRUNC_OPT","0",0);
    setenv("DM_VK_ENC_BATCH","4096",0);
    setenv("DM_VK_ENC_TAIL","32768",0);
    if(!getenv("MC7_UPLOAD_MT"))setenv("DM_VK_UPLOAD_MT","4",1);
    if(!getenv("MC7_UPLOAD_MT_MIN"))setenv("DM_VK_UPLOAD_MT_MIN","131072",1);
    return true;
}
/* CV2P6: stock 0.2.1 only. Use actual host implementations of async
 * pool return, equality-checked state memoization and parallel deswizzle.
 * Keep synchronization, image quality, game timing and thermal protection.
 * The FC/Sparking logs showed expensive pool give-back; Witcher did not.
 * No legacy command hook or Core v2 ABI assumption. */
/* Alternative 0.2.1 R1: restore the measured CV2P18 runtime. Keep
 * native engine async scheduling, working-set policy, texture formats,
 * and shader behavior. Only constrain background compilation at startup
 * and carry the compatible b2 pipeline/key cache across package labels.
 * B10 isolates the default FC cache; explicit host settings are retained. */
static inline bool mc7_alt021_start(const char *build,unsigned avail){
    if(!p1_host_portable(build)||(!p1_021_profile(build)&&!mc7_w5_witcher(build)))return false;
    const char *off=getenv("MC7_ALT021_PERF");
    if(off&&!strcmp(off,"0"))return false;
    bool ok=true;
    if(setenv("DM_VK_PSO_SLOTS",avail&&avail<2048u?"1":"2",0))ok=false;
    /* B2: cap both observed titles at two startup workers. Native
     * asynchronous frame-path scheduling remains unchanged. The engine
     * has its own live memory gate; do not remove pixel-input cover pairs. */
    /* 118.40.114 P40 Hogwarts used 2560 MiB, but this early
     * alternative host policy previously supplied 2048 before P40.
     * Restore the old default only for Hogwarts; adapt the same floor
     * to the 0.2.1 shader-preparation guard. Respect explicit settings. */
    const char *floor=p1_title("/0100F7E00C70E000")?"2560":"2048";
    if(setenv("DM_VK_PREWARM_MEM_MB",floor,0))ok=false;
    if(setenv("DM_VK_PSO_PREP_MIN_AVAIL_MB",floor,0))ok=false;
    /* FC: the 114 ALT021 trace prepared 936 keys on four workers,
     * discarded 472 and then ran under severe memory pressure. Limit
     * startup prewarm worker creation, not the guest's asynchronous
     * graphics/compute policy or the validated cache entries.
     * Preserve explicit zero/one/two, including diagnostic off. */
    if(p1_title("/0100C49025D3E000")||mc7_w5_witcher(build)||
       p1_title("/0100F7E00C70E000")){
        const char *pre=getenv("DM_VK_PREWARM");
        char *end=NULL;
        long workers=pre?strtol(pre,&end,10):0;
        if(!pre||(end!=pre&&!*end&&workers>2))
            if(setenv("DM_VK_PREWARM","2",1))ok=false;
    }
    /* B8: exact Hogwarts, startup pressure trial. The host's preparing
     * step runs before game code and supports PSO_PREP_THREADS. Cap only
     * the number of concurrent compilers; preserve cached entries, the
     * minimum RAM guard, prefetch, and explicit lower worker settings.
     * Do not claim this fixes the first-content image loading cost. */
    if(p1_title("/0100F7E00C70E000")){
        const char *s=getenv("DM_VK_PSO_PREP_THREADS");char *end=NULL;
        long n=s?strtol(s,&end,10):0;
        if(!s||(end!=s&&!*end&&n>2))
            if(setenv("DM_VK_PSO_PREP_THREADS","2",1))ok=false;
    }
    if(!getenv("DM_VK_PCACHE")&&!getenv("DM_VK_PREWARM_FILE")){
        const char *temp=getenv("DM_TEMP");
        char cache[1024];
        if(temp&&temp[0]=='/'){
            /* B10: isolate FC's compiled cache from b2-b9. The native
             * cache validates the vendor UUID, but it is shared across
             * our bridge revisions. A fresh namespace is a controlled
             * recovery attempt, not a confirmed cache corruption fix.
             * Keep the B5 graphics source and all explicit settings.
             * Do not delete or overwrite the old cache or its keys. */
            const char *file=p1_host_022(build)?
                (mc7_b5_fc_upload(build)?"vk_pipelines-MC7_b5-light-r1-022-fp0.bin":"vk_pipelines-MC7_022-fp0.bin"):
                (mc7_b5_fc_upload(build)?"vk_pipelines-MC7_b5-light-r1-fp0.bin":"vk_pipelines-MC7_b2-fp0.bin");
            int n=snprintf(cache,sizeof(cache),"%s/%s",temp,file);
            if(n<=0||(size_t)n>=sizeof(cache)||setenv("DM_VK_PCACHE",cache,0))ok=false;
        }
    }
    return ok;
}
/* B7: original image detail for the exact W3/Hogwarts host only.
 * Source reviewed: vka_resscale.inc reads DM_RES_SCALE once at device
 * start; vka_tex.c uses DM_VK_TEX_SOFT to omit the finest mips.
 * User explicitly requested original detail. Retain valid supersampling
 * choices and leave SGSR/NDSR, swapchain and all FC policy alone.
 * This does not repair game-side dynamic resolution or lighting. */
static inline bool mc7_b7_native_detail(const char *build){
    if(!p1_host_portable(build)||(!p1_title("/01003D100E9C6000")&&
        !p1_title("/0100F7E00C70E000")))return false;
    const char *s=getenv("DM_RES_SCALE");
    bool supersample=s&&(!strcmp(s,"1.25")||!strcmp(s,"1.5")||!strcmp(s,"2"));
    bool ok=true;
    if(!supersample&&setenv("DM_RES_SCALE","1",1))ok=false;
    if(setenv("DM_VK_TEX_SOFT","0",1))ok=false;
    return ok;
}
/* B8: user confirmed B6 lighting in W3 and Hogwarts. Restore the
 * actual precision and texture-availability defaults, independent of
 * B6's changed deswizzle worker count. Keep B7 native-detail guard,
 * B5 FC, Hogwarts light-grid workaround and W3 camera unchanged.
 * No shader-specific sky/goal-area claim; no blanket output rewrite. */
static inline bool mc7_b8_lighting(const char *build){
    if(!p1_host_portable(build)||(!p1_title("/01003D100E9C6000")&&
        !p1_title("/0100F7E00C70E000")))return false;
    bool ok=true;
    if(setenv("MC7_NAN_KEEP","1",0))ok=false;
    if(setenv("MC7_NAN_BITS","1",0))ok=false;
    if(setenv("MC7_NAN_GUARD","0",0))ok=false;
    if(setenv("DM_VK_POOL_FB","1",0))ok=false;
    if(setenv("DM_VK_TABLE_PREMAKE","1",0))ok=false;
    return ok;
}
/* B23: FC 27 on the 0.2.2/0.2.2.1 hosts only (0.2.1 keeps B5 as is).
 * 1. DM_VK_SB_GW=0. Source reviewed (vka_draw.c stage_writes and
 *    make_images, vka_tex.c vka_tex_gw_tbuf_pending, vka_spanix.h): a
 *    sized writable storage buffer marks its stores as a storage texel
 *    buffer's, and every draw then asks "a texel-buffer store pending
 *    anywhere?" three times (make_images and each stage). On 0.2.2 that
 *    whole-memory question walks the new address index's whole cell table
 *    under the texture lock; on 0.2.1 it read one entry. Logs: FC draw path
 *    37.5 us (0.2.2.1) against 7.4 us (0.2.1), writes 19.4 against 2.1,
 *    images+pass+key 12-14 against 1.9; the replay thread CPU-bound at
 *    34-40 fps. The marks are read only through DM_VK_TBUF_GW, which
 *    mc7_peanut_gpt.h already sets to 0 for FC: the walk had no reader.
 *    MC7_TBUF_GW=1 (texel-buffer write-back asked for) keeps the default.
 *    The stores stay tracked as opaque writes, as the host documents.
 * 2. 0.2.1 parity for the three new 0.2.2 data-path switches FC can reach
 *    (each documented as "0 ... as before"): GAR_MEMO (buffer address
 *    translation memo), UBM_HASH (uniform shadow memo) and GMEM_BYPASS
 *    (global-memory helper rewrite). Not a proven lighting fix. 170
 *    restores the first two native defaults for exact b208 only.
 * PN_LOCK_SPIN=50 is already on for FC (mc7_peanut_gpt.h; host log
 * "ArbitrateLock spin: up to 50"). Never overwrites a launcher, Extra
 * environment or user value. */
static inline void mc7_b23_fc022(const char *build){
    if(!p1_host_022(build)||!p1_title("/0100C49025D3E000"))return;
    const char *tgw=getenv("MC7_TBUF_GW");
    if(!(tgw&&*tgw&&strcmp(tgw,"0")))setenv("DM_VK_SB_GW","0",0);
    /* 170 candidate: exact b208 FC only. These upstream caches check
     * the full address/length plus map generations, and the uniform
     * address/length/other-write clock plus update epoch/range respectively.
     * Restore their native defaults without changing an explicit setting.
     * GMEM_BYPASS remains off: it is a separate lowering path. */
    const char *memo=p1_host_0221(build)?"1":"0";
    setenv("DM_VK_GAR_MEMO",memo,0);
    setenv("DM_VK_UBM_HASH",memo,0);
    setenv("DM_VK_GMEM_BYPASS","0",0);
    /* 177: the host's 60 Hz window vote is back (176 turned it off: no gain). */
}
/* P85: preserve full texture mip chains in FC and Sparking on the exact
 * 0.2.2 family. P87 restores the 114 policy: the launcher's instance
 * setting takes precedence, with the old bridge fallback when unset. */
static inline bool mc7_p85_detail(const char *build){
    if(!p1_host_022(build))return false;
    const bool fc=p1_title("/0100C49025D3E000"),db=p1_title("/010035F022078000");
    if(!fc&&!db)return false;
    const char *detail=getenv("MC7_FULL_DETAIL");
    if(!detail||strcmp(detail,"0"))setenv("DM_VK_TEX_SOFT","0",1);
    if(fc){
        const char *inst=getenv("MC7_FC_INSTANCE");
        if(inst&&(!strcmp(inst,"0")||!strcmp(inst,"1")))setenv("DM_VK_INSTANCE",inst,1);
        else setenv("DM_VK_INSTANCE","0",0);
    }
    return true;
}
/* P86: user's universal 1x rule for the reviewed native releases, even
 * titles without a special graphics profile. Docked is the default for
 * the inspected profiles; never overwrite either console-mode value
 * from the app. Other profiles may require handheld (touch/pointer);
 * only the app knows whether 720p was selected or is its own default. */
static inline bool mc7_p86_resolution(const char *build){
    if(!p1_host_portable(build)&&!p1_is_0111_exact(build)&&!p1_host_20(build))return false;
    if(setenv("DM_RES_SCALE","1",1))return false;
    const bool docked_profile=p1_title("/0100C49025D3E000")||p1_title("/010035F022078000")||
        p1_title("/01003D100E9C6000")||p1_title("/0100F7E00C70E000")||
        p1_title("/0100F2C0115B6000")||p1_title("/01007EF00011E000")||
        p1_title("/010075101EF84000")||p1_title("/0100AD80208A8000");
    if(docked_profile&&!getenv("DM_OPMODE")&&setenv("DM_OPMODE","1",0))return false;
    return true;
}
static inline bool mc7_cv6_performance(const char *build){
    (void)mc7_p86_resolution(build);
    if(!p1_host_portable(build))return false;
    const bool fc=p1_title("/0100C49025D3E000");
    const bool db=p1_title("/010035F022078000");
    const bool w3=p1_title("/01003D100E9C6000");
    const bool hog=p1_title("/0100F7E00C70E000");
    if(!fc&&!db&&!w3&&!hog)return false;
    (void)mc7_p85_detail(build);
    (void)mc7_b7_native_detail(build);
    (void)mc7_b8_lighting(build);
    if(fc||db||hog)setenv("DM_VK_GIVEBACK_ASYNC","1",0);
    /* CV2P11: isolate blanket fragment-output zeroing and non-atomic
     * load/op/store emulation. Logs show missing textures independently;
     * these rollbacks are stability experiments, not proven lighting fixes.
     * Preserve the native camera, native resolution and existing fences. */
    if(fc){
        /* P68 was inadvertently disabled with the global output guard.
         * The prior device capture identified NaN bursts in float
         * exposure data. Retain last valid float-target output rather
         * than zeroing ordinary fragment colors. */
        setenv("MC7_NAN_GUARD","0",0);
        setenv("MC7_NAN_HOLD","1",0);
        /* Keep the host's exact first-use texture-table preparation and
         * feedback active. Never eagerly allocate all registered slots. */
        setenv("DM_VK_POOL_FB","1",0);
        setenv("DM_VK_TABLE_PREMAKE","1",0);
        setenv("DM_VK_PRUNE_MS","2",0);
        /* B22: B5 FC policy on 0.2.2/0.2.2.1. No forced dead-image
         * sweep (B14), no zero-share switch (B21: match draw path rose
         * from ~22 to ~34 us a draw against b20) and no render-target
         * trace (B18). The host's own FC defaults apply to all three;
         * explicit launcher or user settings are untouched. */
        mc7_b23_fc022(build);
    }
    /* Restore the 118.40.77 light-grid workaround only for Hogwarts.
     * The original split is not universally atomic; the documented
     * light-grid cells have single writers. Do not enable it for FC/DB. */
    if(hog)setenv("MC7_TBUF_ATOMIC","1",1);
    setenv("DM_VK_VIN_SKIP","1",0);
    setenv("DM_VK_VB_FILTER","1",0);
    setenv("DM_VK_DYN_FILTER","1",0);
    setenv("DM_VK_DRV_MEMO","1",0);
    setenv("DM_VK_DRV_STAMP","1",0);
    setenv("DM_VK_TEX_MEMO","1",0);
    setenv("DM_VK_PASS_KEEP","1",0);
    setenv("DM_VK_BAR_KEEP","1",0);
    setenv("DM_VK_CHUNK_PASS","0",0);
    /* 0.2.2 fixes parallel upload races and splits >=512 KiB textures
     * into row bands. Keep its stock 3-worker/256 KiB scheduling rather
     * than the old wide-upload override; explicit host values survive here. */
    setenv("DM_VK_UPLOAD_MT",p1_host_022(build)?"3":"5",0);
    setenv("DM_VK_UPLOAD_MT_MIN",p1_host_022(build)?"262144":"131072",0);
    setenv("DM_THERMAL_CAP","1",0);
    /* P87: 114 predates the blanket float rewrites. Restore their off
     * defaults for Sparking; retain native atomics and opt-in diagnostics. */
    if(db){
        setenv("MC7_NAN_KEEP","0",0);
        setenv("MC7_NAN_BITS","0",0);
        setenv("MC7_TBUF_ATOMIC","0",0);
    }
    return true;
}
static inline bool mc7_w5_witcher_defaults(const char *build){
    if(!mc7_w5_witcher(build))return false;
    /* mc7_display_prepare selects the camera after checking the pack. */
    setenv("MC7_AUTO_20_9","1",1);
    setenv("MC7_UW","0",1);
    setenv("DM_VK_STRETCH","0",1);
    setenv("DM_VK_PICTURE_ASPECT","16:9",1);
    /* The old split is not atomic under concurrent writes. Native may
     * still show the vendor erratum; do not claim the erratum is solved. */
    setenv("MC7_TBUF_ATOMIC","0",1);
    /* Stock host sweep checks holds, ownership and completed fences. */
    /* W3 CV2P10 SIGSEGV immediately followed a 65-image (141 MiB)
     * dead-image sweep. Keep the stock host's other fence-aware pruning
     * and its memory budget. Temporarily retain GPU-written images rather
     * than force this sweep; retention can increase RAM pressure. */
    setenv("DM_VK_IMG_DEAD","0",0);
    /* B2: protect 1 GiB of host memory without changing image resolution,
     * eviction lifetime rules or the user-selected frame cap. */
    setenv("DM_VK_IMG_RESERVE_MB","1024",0);
    /* Retain W12 texture availability while dropping the W9 serialization
     * experiment, forced direct recording and all W10-W14 capture defaults. */
    /* Revert CV2P14 experiment: feedback also stamps live pool
     * images, so zero new images did not mean it was redundant.
     * Return to the CV2P13 texture availability policy. */
    setenv("DM_VK_EAGER_TEX","1",0);
    if(p1_host_portable(build))setenv("DM_VK_POOL_FB","1",0);
    setenv("MC7_SERIAL_DISPATCH","0",0);
    if(mc7_w6_witcher(build)){
        setenv("MC7_NAN_KEEP","1",0);
        setenv("MC7_NAN_BITS","1",0);
    }
    const char *boost=getenv("MC7_BOOST");
    if(!boost||strcmp(boost,"0")){
        setenv("DM_VK_ADPF","1",0);
        setenv("DM_VK_ADPF_GPU","1",0);
        setenv("DM_VK_ADPF_SPAN","100",0);
        if(mc7_w6_witcher(build)){
            /* Existing upstream ADPF mechanism, not direct clock control.
             * The governor and thermal protection retain authority. */
            setenv("DM_VK_GPU_FLOOR","100",0);
            setenv("DM_VK_GPU_FLOOR_VIA","adpf",0);
            setenv("DM_VK_GPU_FLOOR_ADPF","1",0);
            setenv("DM_VK_GPU_FLOOR_PERIOD","0",0);
        }
    }
    setenv("DM_THERMAL_CAP","1",0);
    return true;
}
#endif /* POSIX environment mutation */
#define MC7_FC_BUILD_655360 "731ae9feaa0c8856657f5123951cf2d2"
/* Set after the FC27 readiness check verifies the local pack and camera words. */
static atomic_bool mc7_fc27_verified_pack;
static inline bool mc7_fc27_docked_655360(const char *build,const char *pack,const char *mode){
    if((!p1_host_20(build)&&!p1_host_portable(build))||!p1_title("/0100C49025D3E000")||(mode&&*mode&&strcmp(mode,"1")))return false;
    if(!pack||!*pack)return atomic_load_explicit(&mc7_fc27_verified_pack,memory_order_relaxed);
    return !strcasecmp(pack,MC7_FC_BUILD_655360)||
        !strcasecmp(pack,MC7_FC_BUILD_655360 "00000000000000000000000000000000");
}
static inline bool p1_new_host(const char *build){
    return !p1_host_portable(build)&&(build||p1_mc7_host)&&((build&&!strcmp(build,"e446caefbb24"))||(build&&!strcmp(build,"ee7947e016f6"))||p1_host_recognized(build))&&
        (p1_title("/0100F2C0115B6000")||p1_title("/0100C49025D3E000"));
}
static inline bool p1_reviewed_host(const char *build){
    return (build&&!strcmp(build,"21d8242068b9"))||p1_new_host(build);
}

static inline bool p40_fc_etc_host(const char *build){
    return p1_host_recognized(build)&&p1_title("/0100C49025D3E000");
}
static inline bool p40_totk_upload_host(const char *build){
    return p1_host_recognized(build)&&p1_title("/0100F2C0115B6000");
}
static inline bool p40_hogwarts_host(const char *build){
    return p1_host_recognized(build)&&p1_title("/0100F7E00C70E000");
}
static inline bool p40_frame_host(const char *build){
    return p40_fc_etc_host(build)||p40_totk_upload_host(build)||p40_hogwarts_host(build);
}
/* P63 (118.40.115): titles whose BC textures go to ETC2/EAC on the GPU,
 * Android 17 included: FC 27, TOTK, Hogwarts Legacy and DRAGON BALL Sparking!
 * ZERO. 118.40.117 kept it to the exact 0.1.11; 118.40.118: the family again
 * (0.1.11 and 2.0). 117 on 2.0 without it: 1.6 GiB of images, 2.75 M major
 * faults and frames of 1-2.7 s, against 679 k with it in 116. */
static inline bool p63_etc_title_host(const char *build){
    return p1_is_0111(build)&&(p1_title("/0100C49025D3E000")||p1_title("/0100F2C0115B6000")||
        p1_title("/0100F7E00C70E000"));
}
/* P64 (118.40.117): the shader loop guard follows the 0.1.11 profile family
 * (0.1.11 and 2.0), on its own gate (ETC2 above has one too).
 * 118.40.119: not FC 27 by default (MC7_LOOP_GUARD=1 still guards it). It
 * came with 115 against runaway loops FC never showed (no GPU part of
 * seconds, no device loss up to 114), and it puts a counter and a second
 * exit in every loop (584 in 128 modules by the 118 log), in the light,
 * shadow and screen-space loops of the GPU-bound cutscenes too. 114, the
 * user's reference for the players' shadows, had none. */
static inline bool p64_guard_title_host(const char *build){
    return p1_is_0111(build)&&(p1_title("/0100F2C0115B6000")||
        p1_title("/0100F7E00C70E000"));
}

/* Native push is an explicit experiment, never a feature fabrication. */
static inline bool p5_push_allowed(const char *build,const char *opt){
    return p1_reviewed_host(build)&&opt&&!strcmp(opt,"1");
}
/* P40: 118.40.22 defaulted native push on for FC 27; the game crashed in
 * libGLES_mali.so (SIGSEGV, read of 0x4) right after the first native push
 * (compute, storage buffers), the third reproduction of the R58/R60 crash.
 * Back to the explicit opt-in for every title. */
static inline bool p40_push_requested(const char *build,const char *opt){
    return p5_push_allowed(build,opt);
}

/* P30: these packages implement their own Mali shadow buffers and BCN
 * decoder. Never route them through the standard NXNative emulation.
 * Match a complete Android process name or its colon-delimited child. */
static inline bool p30_process_matches(const char *name,const char *pkg){
    size_t n=strlen(pkg);
    return name&&!strncmp(name,pkg,n)&&(name[n]=='\0'||name[n]==':');
}
static inline bool p30_mali_package(const char *name){
    return p30_process_matches(name,"dev.nxnative.peanutmali.gpt")||
           p30_process_matches(name,"dev.nxnative.peanutmali.lab")||
           p30_process_matches(name,"dev.nxnative.peanutmali.mc7")||   /* Peanut Mali GPT MC7: the fork's Mali work on Peanuts 0.1.11 */
           (name&&!strncmp(name,"dev.nxnative.peanutmali.",24));
}
static inline bool p30_mc7_package(const char *name){return p30_process_matches(name,"dev.nxnative.peanutmali.mc7");}
static inline bool p30_mali_reviewed(const char *build){
    /* 723fe0b3e8f9: the reviewed lab build; a42f0a17fb1a: v0.3-preview;
     * 89d89b63ae39: v0.4-preview (Peanuts Native 0.1.10 base);
     * 08647d5c / ac0804e0 / d62c93af: MaliPeanutGPT Community Preview 1. */
    return build&&(!strcmp(build,"723fe0b3e8f9")||
                  !strcmp(build,"723fe0b3e8f9f29fbc22143031ea562be8e27860")||
                  !strncmp(build,"a42f0a17fb1a",12)||!strncmp(build,"89d89b63ae39",12)||
                  !strncmp(build,"08647d5c",8)||!strncmp(build,"ac0804e0",8)||
                  !strncmp(build,"d62c93af",8));
}
