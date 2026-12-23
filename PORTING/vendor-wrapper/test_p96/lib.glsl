// the translator's shapes for a library of 64 lanes (HelperFunctionManager.cs, InstEmitWarp.cs)
uint lane32(){ return gl_SubgroupInvocationID&31u; }
float ShuffleXor(float v,uint index,uint mask,out bool valid){
  uint clampv=mask&31u,seg=(mask>>8)&31u,lane=gl_SubgroupInvocationID&31u,lo=lane&seg,hi=(clampv&~seg)|lo,src=lane^index;
  valid=src<=hi; float r=subgroupShuffle(v,(gl_SubgroupInvocationID&0x60u)|src); return valid?r:v; }
float Shuffle(float v,uint index,uint mask,out bool valid){
  uint clampv=mask&31u,seg=(mask>>8)&31u,lane=gl_SubgroupInvocationID&31u,lo=lane&seg,hi=(clampv&~seg)|lo,src=(index&~seg)|lo;
  valid=src<=hi; float r=subgroupShuffle(v,(gl_SubgroupInvocationID&0x60u)|src); return valid?r:v; }
uint BALLOT(bool p){ uint lo=subgroupBallot(p).x,hi=subgroupBallot(p).y; return mix(lo,hi,(gl_SubgroupInvocationID&32u)!=0u); }
