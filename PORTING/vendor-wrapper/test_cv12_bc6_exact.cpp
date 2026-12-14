// SPDX-License-Identifier: MIT
// Compare exact BC6 half-bit output before the ASTC encoder.
#define BCDEC_IMPLEMENTATION
#include "bcdec.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>
static std::vector<uint8_t> read(const char* p){
    std::ifstream f(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
static uint32_t word(const uint8_t* p){
    return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
int main(int argc,char** argv){
    if(argc!=4)return 2;
    bool sign=std::atoi(argv[1])==10;
    auto bc=read(argv[2]), gpu=read(argv[3]);
    if(bc.empty()||bc.size()%16||gpu.size()!=bc.size()*16)return 2;
    unsigned n=bc.size()/16, mismatch=0, polarity=0, maxerr=0;
    unsigned per_mode[32]={};
    for(unsigned k=0;k<n;k++){
        uint16_t ref[48]={};
        bcdec_bc6h_half(bc.data()+16*k,ref,12,sign);
        unsigned m=bc[k*16]&31u;
        if((m&2u)==0)m&=1u;
        for(unsigned i=0;i<16;i++)for(unsigned c=0;c<3;c++){
            uint32_t a=word(gpu.data()+16*(16*k+i)+4*c), b=ref[3*i+c];
            if(a>65535u)return 2;
            if(a!=b){
                unsigned err=unsigned(std::abs(int(a&32767u)-int(b&32767u)));
                maxerr=std::max(maxerr,err);
                mismatch++;per_mode[m]++;
                if(((a^b)&32768u)&&(a&32767u)&&(b&32767u))polarity++;
            }
        }
    }
    for(unsigned m=0;m<32;m++)if(per_mode[m])std::printf("BC6 exact decoder source mode %u mismatch=%u\n",m,per_mode[m]);
    bool ok=mismatch==0;
    std::printf("CV12 exact BC6 mode %d blocks=%u mismatches=%u max_half_bits=%u polarity=%u decoder_gate=%d\n",sign?10:9,n,mismatch,maxerr,polarity,int(ok));
    return 0;
}
