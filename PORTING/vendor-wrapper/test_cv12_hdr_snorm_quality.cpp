// SPDX-License-Identifier: MIT
// Independent candidate quality tests: Arm ASTC decoder + bcdec.
// No Vulkan image-format remapping is tested here, and no runtime
// eligibility is inferred from a successful compression dispatch.
#include <astcenc.h>
#define BCDEC_IMPLEMENTATION
#define BCDEC_BC4BC5_PRECISE
#include "bcdec.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
static std::vector<uint8_t> read(const char* p){
    std::ifstream f(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
static void check(bool ok,const char* msg){
    if(!ok){std::fprintf(stderr,"%s\n",msg);std::exit(1);}
}
static std::vector<float> decode(const std::vector<uint8_t>& data,unsigned n,bool hdr){
    check(data.size()==16ull*n,"ASTC block length mismatch");
    astcenc_config config{};
    auto profile=hdr?ASTCENC_PRF_HDR:ASTCENC_PRF_LDR;
    check(astcenc_config_init(profile,4,4,1,ASTCENC_PRE_FASTEST,ASTCENC_FLG_DECOMPRESS_ONLY,&config)==ASTCENC_SUCCESS,"ASTC decoder config");
    astcenc_context* ctx=nullptr;
    check(astcenc_context_alloc(&config,1,&ctx)==ASTCENC_SUCCESS,"ASTC decoder alloc");
    std::vector<float> rgba(64ull*n);
    void* ptr=rgba.data();
    astcenc_image img{4*n,4,1,ASTCENC_TYPE_F32,&ptr};
    astcenc_swizzle sw{ASTCENC_SWZ_R,ASTCENC_SWZ_G,ASTCENC_SWZ_B,ASTCENC_SWZ_A};
    check(astcenc_decompress_image(ctx,data.data(),data.size(),&img,&sw,0)==ASTCENC_SUCCESS,"ASTC decode");
    for(unsigned k=0;k<n;k++){
        astcenc_block_info info{};
        check(astcenc_get_block_info(ctx,data.data()+16*k,&info)==ASTCENC_SUCCESS&&!info.is_error_block,"illegal ASTC block");
    }
    astcenc_context_free(ctx);
    for(float x:rgba)check(std::isfinite(x),"nonfinite ASTC texel");
    return rgba;
}
// CPU reference only: encode the exact same BC6 corpus with Arm's
// thorough HDR encoder, in the same one-/two-plane representation.
// Compare using the identical independent decoder and quality thresholds.
static std::vector<uint8_t> reference_hdr_blocks(const std::vector<uint8_t>& bc,bool signed_bc,bool negative,int channel=-1){
    check(!bc.empty()&&bc.size()%16==0,"BC6 reference input size");
    unsigned n=bc.size()/16;
    std::vector<float> pixels(64ull*n);
    for(unsigned k=0;k<n;k++){
        float ref[48]={};
        bcdec_bc6h_float(bc.data()+16*k,ref,12,signed_bc);
        for(unsigned i=0;i<16;i++){
            auto pos=(size_t(i/4)*4*n+4*k+i%4)*4;
            for(unsigned c=0;c<3;c++){
                float v=ref[3*i+(channel<0?c:channel)];
                check(std::isfinite(v),"nonfinite BC6 reference");
                pixels[pos+c]=std::max(0.0f,negative?-v:v);
            }
            pixels[pos+3]=1.0f;
        }
    }
    astcenc_config config{};
    check(astcenc_config_init(ASTCENC_PRF_HDR,4,4,1,ASTCENC_PRE_THOROUGH,0,&config)==ASTCENC_SUCCESS,"HDR reference config");
    astcenc_context* ctx=nullptr;
    check(astcenc_context_alloc(&config,1,&ctx)==ASTCENC_SUCCESS,"HDR reference context");
    void* ptr=pixels.data();
    astcenc_image img{4*n,4,1,ASTCENC_TYPE_F32,&ptr};
    astcenc_swizzle sw{ASTCENC_SWZ_R,ASTCENC_SWZ_G,ASTCENC_SWZ_B,ASTCENC_SWZ_A};
    std::vector<uint8_t> blocks(16ull*n);
    check(astcenc_compress_image(ctx,&img,&sw,blocks.data(),blocks.size(),0)==ASTCENC_SUCCESS,"HDR reference compress");
    astcenc_context_free(ctx);
    return blocks;
}
static void reference_hdr(const std::vector<uint8_t>& bc,bool signed_bc,bool negative,const char* output){
    auto blocks=reference_hdr_blocks(bc,signed_bc,negative);
    std::ofstream out(output,std::ios::binary);
    out.write(reinterpret_cast<const char*>(blocks.data()),blocks.size());
    check(bool(out),"HDR reference output");
}
// Explore independent scalar HDR channels, removing shared RGB weights.
// This remains compressed ASTC, but costs 3 or 6 blocks per logical block.
// Do not activate this representation without host integration and budget tests.
static void reference_scalar_hdr(const std::vector<uint8_t>& bc,bool signed_bc,char** gpu=nullptr){
    check(!bc.empty()&&bc.size()%16==0,"scalar BC6 reference input");
    unsigned n=bc.size()/16;
    std::vector<float> positive[3],negative[3];
    for(int c=0;c<3;c++){
        positive[c]=decode(gpu?read(gpu[c]):reference_hdr_blocks(bc,signed_bc,false,c),n,true);
        if(signed_bc)negative[c]=decode(gpu?read(gpu[c+3]):reference_hdr_blocks(bc,true,true,c),n,true);
    }
    double sq=0,log_sq=0,energy=0,maxerr=0;
    unsigned wrong_sign=0;
    for(unsigned k=0;k<n;k++){
        float ref[48]={};
        bcdec_bc6h_float(bc.data()+16*k,ref,12,signed_bc);
        for(unsigned i=0;i<16;i++){
            size_t pos=(size_t(i/4)*4*n+4*k+i%4)*4;
            for(int c=0;c<3;c++){
                double x=ref[3*i+c],y=positive[c][pos];
                if(signed_bc)y-=negative[c][pos];
                check(std::isfinite(x)&&std::isfinite(y),"nonfinite scalar HDR");
                double e=y-x;
                sq+=e*e;energy+=x*x;maxerr=std::max(maxerr,std::abs(e));
                double l=std::copysign(std::log1p(std::abs(y)),y)-
                    std::copysign(std::log1p(std::abs(x)),x);
                log_sq+=l*l;
                if(std::abs(x)>1e-3&&x*y<0)wrong_sign++;
            }
        }
    }
    double logrmse=std::sqrt(log_sq/(48.*n));
    std::printf("CV12 scalar HDR %s signed=%d blocks=%u bytes_per_block=%u relative_RMSE=%g maxerr=%g HDR_log_RMSE=%g wrong_sign=%u sign_gate=%d error_gate=%d runtime_ready=0\n",
        gpu?"GPU":"reference",int(signed_bc),n,signed_bc?96u:48u,std::sqrt(sq/std::max(energy,1e-30)),maxerr,logrmse,wrong_sign,int(wrong_sign==0),int(logrmse<=0.10));
}
int main(int argc,char** argv){
    if(argc>=4&&std::strcmp(argv[1],"--scalar-gpu")==0){
        int mode=std::atoi(argv[2]);
        check((mode==9&&argc==7)||(mode==10&&argc==10),"scalar GPU plane count");
        reference_scalar_hdr(read(argv[3]),mode==10,argv+4);
        return 0;
    }
    if(argc==4&&std::strcmp(argv[1],"--scalar-reference")==0){
        int mode=std::atoi(argv[2]);
        check(mode==9||mode==10,"scalar reference mode");
        reference_scalar_hdr(read(argv[3]),mode==10);
        return 0;
    }
    if(argc>=2&&std::strcmp(argv[1],"--reference")==0){
        check(argc==5||argc==6,"usage: quality --reference 9|10 bc.bin positive.astcbin [negative.astcbin]");
        int mode=std::atoi(argv[2]);
        check((mode==9&&argc==5)||(mode==10&&argc==6),"HDR reference plane count");
        auto bc=read(argv[3]);
        reference_hdr(bc,mode==10,false,argv[4]);
        if(mode==10)reference_hdr(bc,true,true,argv[5]);
        return 0;
    }
    check(argc==4||argc==5,"usage: quality mode bc.bin astc.bin [negative.astc.bin]");
    int mode=std::atoi(argv[1]);
    check(mode==5||mode==7||mode==9||mode==10||mode==12,"unknown format");
    bool hdr=mode==9||mode==10, dual=mode==10, split=mode==12;
    check(((dual||split)&&argc==5)||(!(dual||split)&&argc==4),"wrong plane count");
    auto bc=read(argv[2]);
    unsigned stride=mode==5?8:16;
    check(!bc.empty()&&bc.size()%stride==0,"BC input size");
    unsigned n=bc.size()/stride;
    auto a=decode(read(argv[3]),n,hdr);
    std::vector<float> b;
    if(dual||split)b=decode(read(argv[4]),n,hdr);
    int channels=mode==5?1:(mode==7||split)?2:3;
    double sq=0,maxerr=0,refenergy=0,log_sq=0;
    unsigned sign_errors=0,negative=0;
    for(unsigned k=0;k<n;k++){
        float ref[48]={};
        const uint8_t* p=bc.data()+k*stride;
        if(mode==5)bcdec_bc4_float(p,ref,4,1);
        else if(mode==7||split)bcdec_bc5_float(p,ref,8,1);
        else bcdec_bc6h_float(p,ref,12,dual);
        for(unsigned i=0;i<16;i++){
            auto pos=(size_t(i/4)*4*n+4*k+i%4)*4;
            for(int c=0;c<channels;c++){
                unsigned physical=mode==7&&c==1?3:c;
                float v=split?(c==0?a[pos]:b[pos]):a[pos+physical];
                if(dual)v-=b[pos+physical];
                if(!hdr)v=2*v-1;
                double x=ref[i*channels+c],y=v;
                check(std::isfinite(x)&&std::isfinite(y),"nonfinite reference or sample");
                double e=y-x;
                sq+=e*e;refenergy+=x*x;maxerr=std::max(maxerr,std::abs(e));
                if(x<0)negative++;
                if(std::abs(x)>1e-3&&x*y<0)sign_errors++;
                if(hdr){
                    double l=std::copysign(std::log1p(std::abs(y)),y)-std::copysign(std::log1p(std::abs(x)),x);
                    log_sq+=l*l;
                }
            }
        }
    }
    double rmse=std::sqrt(sq/(16.*n*channels));
    double logrmse=std::sqrt(log_sq/(16.*n*channels));
    std::printf("CV12 mode %d blocks=%u RMSE=%g maxerr=%g relative_RMSE=%g HDR_log_RMSE=%g negative_samples=%u wrong_sign=%u\n",
        mode,n,rmse,maxerr,std::sqrt(sq/std::max(refenergy,1e-30)),logrmse,negative,sign_errors);
    // Deliberately report the representation gate separately from the
    // process exit code: all formats are measured in a single CI run.
    bool sign_gate=sign_errors==0;
    bool error_gate=hdr?(logrmse<=0.10):(rmse<=0.025&&maxerr<=0.08);
    std::printf("CV12 candidate mode %d sign_gate=%d error_gate=%d runtime_ready=0\n",mode,int(sign_gate),int(error_gate));
    // This is a measurement, not automatic activation. Signed descriptor
    // tracking and native HDR feature enablement are still required.
    return 0;
}
