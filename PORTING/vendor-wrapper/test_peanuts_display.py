#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the upstream launcher profiles and fit math without game data.
Usage: python3 test_peanuts_display.py /path/to/peanuts-native
"""
import os
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path
from tempfile import TemporaryDirectory

driver = Path(__file__).resolve().parent
host = Path(sys.argv[1]).resolve()
check = r"""
#include <assert.h>
#include "mc7_display.h"
#include "dm/host/aspect_plan.h"
#include "dm/gfx/vk_android/vka_present_fit.h"

int main(int argc, char **argv){
    assert(argc==2);
    const char *rows=getenv("DM_ASPECT_PLAN");
    struct asp_plan plan;
    int n=asp_plan_parse(rows,argv[1],&plan);
    assert(n>=0);
    if(n>0){
        assert(mc7_display_prepare()==MC7_DISPLAY_NATIVE);
        for(unsigned i=0;i<plan.n;i++){
            uint32_t word;
            assert(asp_word(plan.row+i,20./9.,&word));
        }
    }
    setenv("DM_TEMP",getenv("MC7_TEST_PATH"),1);
    setenv("DM_BUILD_COMMIT","8d8214e74b60",1);
    enum mc7_display_mode mode=mc7_display_prepare();
    assert(mode!=MC7_DISPLAY_HOST);
    if(n>0)assert(mode==MC7_DISPLAY_NATIVE);
    else if(!p1_title("/0100C49025D3E000")&&!p1_title("/0100A250097F0000"))assert(mode==MC7_DISPLAY_SHADER);
    assert(!getenv("DM_RES_SCALE"));
    const double shape=asp_shape(getenv("DM_VK_PICTURE_ASPECT"));
    assert(fabs(shape-20./9.)<1e-6);
    int r[4];
    vka_fit_rect(2400,1080,asp_width(1920,shape),1080,0,100,5000,5000,r);
    assert(!r[0]&&!r[1]&&r[2]==2400&&r[3]==1080);
    vka_fit_rect(2520,1080,2400,1080,0,100,5000,5000,r);
    assert(r[0]==60&&!r[1]&&r[2]==2400&&r[3]==1080);
    printf("%d %d",mode,n);
}
"""
profiles = sorted(host.glob('dm/games/*/game.tsv'))
assert profiles
modes = Counter()
rows_checked = 0
with TemporaryDirectory() as tmp:
    exe = Path(tmp)/'check-display'
    subprocess.run([os.getenv('CC','cc'),'-std=gnu11','-Wall','-O2','-I',driver,'-I',host,
                    '-x','c','-','-o',exe,'-lm'],input=check,text=True,check=True)
    for path in profiles:
        text = path.read_text()
        rows = [line.split('\t')[1:5] for line in text.splitlines() if line.startswith('aspect_plan\t')]
        builds = re.findall(r'^build\t.*?main=([0-9a-f]{32})',text,re.M)
        assert builds, path
        for build in builds:
            env = {'MC7_TEST_PATH':'/test/'+path.parent.name,'PN_BUILD_ID':build.upper()}
            if any(row[0]==build for row in rows):
                env['DM_ASPECT_PLAN']=';'.join(','.join(r) for r in rows)
            result = subprocess.run([exe,build],env=env,text=True,capture_output=True)
            assert not result.returncode,(path,build,result.stderr)
            mode,count = map(int,result.stdout.split())
            modes[mode]+=1
            rows_checked+=count
print(len(profiles),'profiles,',sum(modes.values()),'builds,',rows_checked,'native rows,',
      modes[1],'native routes,',modes[2],'shader routes,',modes[3],'FC27 scan routes')
