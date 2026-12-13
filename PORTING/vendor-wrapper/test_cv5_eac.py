# SPDX-License-Identifier: GPL-3.0-or-later
import pathlib, subprocess, tempfile
root = pathlib.Path(__file__).parent
prefix = (root / 'test_bc7_etc.py').read_text().split('prefix = r"""')[1].split('"""')[0]
test = r"""
#include <assert.h>
int main(void){
  for(int kind=0;kind<=2;kind++){
    int top=kind==0?255:kind==1?2047:1023;
    for(int v=kind==2?-1023:0;v<=top;v++){
      for(int p=0;p<16;p++)g_v[p]=v;
      eac_encode(kind,0);
      assert((g_w0&0xf000)==0);
      int base=g_w0&255;
      if(kind==2&&base>=128)base-=256;
      int table=(g_w0>>8)&15;
      uint64_t bits=bswap32(g_w0)&65535;
      bits=(bits<<32)|bswap32(g_w1);
      for(int p=0;p<16;p++){
        int sel=(bits>>(3*p))&7;
        int result=kind==0?base:8*base+(kind==1?4:0)+EAC_MOD[table*8+sel];
        assert(result==v);
      }
    }
  }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    for name in ['mc7_bc_etc2_linear.comp','mc7_bc_etc2.comp']:
        c = pathlib.Path(tmp)/'flat.c'
        c.write_text(prefix+'\n'+'\n'.join((root/name).read_text().splitlines()[1:])+test)
        subprocess.run(['cc','-std=c11','-O2',str(c),'-lm','-o',tmp+'/flat'],check=True)
        subprocess.run([tmp+'/flat'],check=True)
