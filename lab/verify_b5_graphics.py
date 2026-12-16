#!/usr/bin/env python3
# Shared strict B5 preservation gate for policy and packaging.
import hashlib
from pathlib import Path
s=Path('PORTING/vendor-wrapper/mc7_vendor_hal.c').read_bytes()
for new,old in [
    ("        const bool fill=fill_on&&u8&&!mask&&!f32&&\n            (!mc7_b19_menu_variant_only(getenv(\"DM_BUILD_COMMIT\"))||mc7_b20_flat_fill(ci+i));".encode(),"        const bool fill=fill_on&&u8&&!mask&&!f32;".encode()),
    ("        if(mc7_b19_menu_variant_only(getenv(\"DM_BUILD_COMMIT\"))){\n            /* No throwaway P62 SPIR-V. Classify only when a P69\n             * variant is requested; base module remains unmodified. */\n            if(mc7_bg69_on()>0){\n                int bc=mc7_bg_classify(ci->pCode,ci->codeSize/4);\n                if(bc){mc7_bg_note(h,bc);bg=true;}\n            }\n        }else{\n            size_t un=0;int bc=0;uw=mc7_bg_vs(ci->pCode,ci->codeSize/4,&un,&bc);\n            if(uw){uwm=*ci;uwm.pCode=uw;uwm.codeSize=un*4;ci=&uwm;mc7_bg_note(h,bc);bg=true;}\n        }".encode(),"        size_t un=0;int bc=0;uw=mc7_bg_vs(ci->pCode,ci->codeSize/4,&un,&bc);\n        if(uw){uwm=*ci;uwm.pCode=uw;uwm.codeSize=un*4;ci=&uwm;mc7_bg_note(h,bc);bg=true;}".encode()),
    ("            const bool fc114=mc7_b5_fc_upload(build);\n            const bool stock=fc114||p1_host_022(build);\n            setenv(\"DM_VK_UPLOAD_MT\",mt&&*mt?mt:(stock?\"3\":\"5\"),1);\n            setenv(\"DM_VK_UPLOAD_MT_MIN\",mn&&*mn?mn:(stock?\"262144\":\"131072\"),1);".encode(),"            const bool fc114=mc7_b5_fc_upload(build);\n            setenv(\"DM_VK_UPLOAD_MT\",mt&&*mt?mt:(fc114?\"3\":\"5\"),1);\n            setenv(\"DM_VK_UPLOAD_MT_MIN\",mn&&*mn?mn:(fc114?\"262144\":\"131072\"),1);".encode()),
    ("        if(p1_021_profile(build))LOGI(\"%s: portable title profiles enabled; legacy command hooks disabled\",p1_host_022(build)?\"N022\":\"N021\");".encode(),"        if(p1_021_profile(build))LOGI(\"N021: portable title profiles enabled; legacy command hooks disabled\");".encode()),
]:
    assert s.count(new)==1, 'unexpected HAL change'
    s=s.replace(new,old)
for name,expected in [('mc7_witcher_fb.h','ab3ed4dc97f45d4a47eb60a7331484d2fde6d948'),('mc7_bc_upload.h','d52974a24d852cbe4ab9f8cc7f2f642c4b98d962')]:
    original=Path('PORTING/vendor-wrapper',name).read_bytes().replace(b'p1_host_portable(',b'p1_host_021(')
    assert hashlib.sha1(b'blob '+str(len(original)).encode()+b'\0'+original).hexdigest()==expected, name+' beyond host gate changes'
s=s.replace(b'p1_host_portable(',b'p1_host_021(')
assert hashlib.sha1(b'blob '+str(len(s)).encode()+b'\0'+s).hexdigest()=='be9de91a7fed0b4c5e619ea3a8324256d6252bd1', 'B5 HAL beyond portable gate changes'
print('PASS: B5 baseline after only the four reviewed HAL deltas; pinned W3/BC sources')
