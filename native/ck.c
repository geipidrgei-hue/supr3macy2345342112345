#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <sys/uio.h>
#include <unistd.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
static int g;
static int rd(uint64_t a,void*b,size_t n){struct iovec l={b,n},r={(void*)(uintptr_t)a,n};return process_vm_readv(g,&l,1,&r,1,0)==(ssize_t)n;}
int main(){g=17466;float v[16];uint64_t cands[]={0x73cab0df30ULL};
for(int i=0;i<1;i++){if(!rd(cands[i]+0x4e930,v,64)){puts("bad");continue;}
printf("nat=0x%llx: %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f\n",(unsigned long long)cands[i],v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10],v[11],v[12],v[13],v[14],v[15]);}
return 0;}
