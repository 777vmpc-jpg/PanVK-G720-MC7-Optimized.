#include "mc7_b24_atomic_lower.hpp"
#include <fstream>
#include <iostream>
int main(int argc,char **argv){
    if(argc!=3)return 2;
    std::ifstream f(argv[1],std::ios::binary|std::ios::ate);
    if(!f)return 3;
    auto n=f.tellg();if(n<20||n%4)return 4;
    f.seekg(0);std::vector<uint32_t> in(static_cast<size_t>(n)/4),out;
    if(!f.read(reinterpret_cast<char*>(in.data()),n))return 5;
    unsigned changed=0;
    if(mc7_b24_lower(in.data(),in.size(),0,0,1,out,changed))return 6; // collision
    if(mc7_b24_lower(in.data(),in.size(),0,999,2,out,changed))return 7; // absent
    if(!mc7_b24_lower(in.data(),in.size(),0,0,2,out,changed)||changed!=1)return 8;
    std::ofstream g(argv[2],std::ios::binary);
    g.write(reinterpret_cast<const char*>(out.data()),out.size()*4);
    if(!g)return 9;
    std::cout<<"R32UI atomic pointer lowered to SSBO alias binding 2; sites="<<changed<<"\n";
    return 0;
}
