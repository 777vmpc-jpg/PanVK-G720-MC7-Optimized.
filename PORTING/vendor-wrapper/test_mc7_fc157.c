/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_fc157.h"
#include "mc7_p1_host.h"
#include "mc7_fc161.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    const char *game="dev.peanuts.android.test:game",*build="24ce8a91a101";
    const char *main_id="731AE9FEAA0C8856657F5123951CF2D200000000000000000000000000000000";
    const char *temp="/Android/data/dev.peanuts.android.test/files/temp/0100C49025D3E000";
    assert(!mc7_fc157_match(game,build,NULL,main_id));
    assert(mc7_fc157_match(game,build,temp,main_id));
    assert(mc7_fc157_match(game,build,"/x/0100C49025D3E000/","731ae9feaa0c8856657f5123951cf2d2"));
    assert(!mc7_fc157_match("dev.peanuts.android.test",build,temp,main_id));
    assert(!mc7_fc157_match("dev.peanuts.android.test:game2",build,temp,main_id));
    assert(!mc7_fc157_match(game,"24ce8a91a101x",temp,main_id));
    assert(!mc7_fc157_match(game,build,temp,"731AE9FEAA0C8856657F5123951CF2D2x"));
    assert(!mc7_fc157_match(game,build,temp,"464512b32a94dd3b6517a5b5d711d0d0"));
    assert(!mc7_fc157_match(game,build,"/x/010035F022078000",main_id));
    assert(!mc7_fc157_match(game,build,"/x/0100C49025D3E000.save",main_id));
    assert(!mc7_fc157_match(game,build,temp,NULL));
    assert(!p1_host_portable(build)&&!p1_host_recognized(build));
    assert(!strcmp(mc7_fc157_cache_owner(),"dev.nxnative.android.peanuts"));
    const char *host="dev.nxnative.android.peanuts:game",*rev="b208b0cc8ca4";
    const char *folder="/storage/emulated/0/Android/data/dev.nxnative.android.peanuts/files/temp/0100C49025D3E000";
    assert(!mc7_fc_scoped_exposure()&&!mc7_fc161());
    assert(mc7_fc163_native_match(host,rev,folder,main_id,NULL));
    assert(mc7_fc163_native_match(host,rev,"/t/0100C49025D3E000/",MC7_FC_BUILD_655360,""));
    assert(!mc7_fc163_native_match(host,rev,NULL,main_id,NULL));
    assert(!mc7_fc163_native_match(host,rev,folder,NULL,NULL));
    assert(!mc7_fc163_native_match(host,rev,folder,main_id,"130"));
    assert(!mc7_fc163_native_match(host,rev,folder,main_id,"0"));
    assert(!mc7_fc163_native_match(game,rev,folder,main_id,NULL));
    assert(!mc7_fc163_native_match(host,build,folder,main_id,NULL));
    assert(!mc7_fc163_native_match(host,"7ee9f0c957e9",folder,main_id,NULL));
    assert(!mc7_fc163_native_match(host,rev,"/t/0100C49025D3E000.bad",main_id,NULL));
    assert(!mc7_fc163_native_match(host,rev,"/t/010035F022078000",main_id,NULL));
    assert(!mc7_fc163_native_match(host,rev,folder,MC7_FC_BUILD_655360 "Z",NULL));
    atomic_store(&mc7_fc163_legacy_active,true);
    assert(!mc7_fc157()&&!mc7_fc_scoped_exposure()&&!mc7_fc161());
    assert(!strcmp(mc7_fc157_cache_owner(),"dev.nxnative.android.peanuts"));
    atomic_store(&mc7_fc163_legacy_active,false);
    puts("PASS FC 163: exact b208 uses 158 legacy lighting; Core separate");
    atomic_store(&mc7_fc157_active,true);
    assert(!strcmp(mc7_fc157_cache_owner(),"dev.peanuts.android.test"));
    const unsigned big[]={512,512,512,512,898,898,898,1024};
    for(unsigned mask=0;mask<256;mask++){
        unsigned cap[8]={0},n=0,f=0;
        for(unsigned i=0;i<8;i++)if(mask&(1u<<i)){cap[i]=big[i];n++;}
        unsigned floor=mc7_fc157_threshold(cap,8);
        if(floor){
            for(unsigned i=0;i<8;i++)if(cap[i]>=floor){
                assert(mask&(1u<<i));f++;
            }
            assert(n>=4&&f>=2&&f<n);
        }
        if(mask==255)assert(f==4);
        if(mask==15||mask==240||mask==143)assert(!floor);
    }
    for(unsigned a=0;a<3;a++)for(unsigned b=0;b<3;b++)
        assert(mc7_fc157_scratch(a,b)==(a>b?a:b));
    puts("FC 157: exact game, core, package, cache owner, 256 CPU masks and reset pressure PASS");
    return 0;
}
