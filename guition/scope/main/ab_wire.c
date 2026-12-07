#include "ab_wire.h"
#include <inttypes.h>

uint32_t ab_crc32(const uint8_t *raw,size_t count)
{
    uint32_t crc=0xffffffff;
    for(size_t i=0;i<count;i++){
        crc^=raw[i];
        for(unsigned b=0;b<8;b++) crc=(crc>>1) ^ (0xedb88320u & (0u-(crc&1u)));
    }
    return ~crc;
}
int ab_header(FILE *out,uint32_t boot,uint32_t seq)
{
    return fprintf(out,"\nAB_START 2 %08" PRIx32 "%08" PRIx32 " %u\n",boot,seq,AB_FRAMES)<0?-1:fflush(out);
}
int ab_frame(FILE *out,unsigned index,unsigned rate,unsigned samples,unsigned t_us,unsigned duration_us,const uint8_t *raw)
{
    if(!out || !raw || samples%4 || index>=AB_FRAMES) return -1;
    const unsigned len=samples/4;
    if(fprintf(out,"AB_FRAME %u %u %u %u %u %08" PRIx32 "\n",index,rate,samples,t_us,duration_us,ab_crc32(raw,len))<0) return -1;
    static const char digits[]="0123456789abcdef";
    char line[2*AB_CHUNK+1];
    for(unsigned base=0;base<len;base+=AB_CHUNK){
        const unsigned n=len-base>AB_CHUNK?AB_CHUNK:len-base;
        for(unsigned i=0;i<n;i++){line[2*i]=digits[raw[base+i]>>4];line[2*i+1]=digits[raw[base+i]&15];}
        line[2*n]=0;
        if(fprintf(out,"AB_DATA %u %u %s\n",index,base,line)<0) return -1;
    }
    return fflush(out);
}
int ab_end(FILE *out,uint32_t boot,uint32_t seq)
{
    return fprintf(out,"AB_END %08" PRIx32 "%08" PRIx32 "\n",boot,seq)<0?-1:fflush(out);
}
