#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>

enum { AB_FRAMES=6, AB_CHUNK=192 };
uint32_t ab_crc32(const uint8_t *raw,size_t count);
int ab_header(FILE *out,uint32_t boot,uint32_t seq);
int ab_frame(FILE *out,unsigned index,unsigned rate,unsigned samples,unsigned t_us,unsigned duration_us,const uint8_t *raw);
int ab_end(FILE *out,uint32_t boot,uint32_t seq);
