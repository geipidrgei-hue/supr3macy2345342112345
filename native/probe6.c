#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <math.h>
#include <sys/uio.h>
static int gpid;
static int rd(uint64_t a, void*b, size_t n){struct iovec l={b,n},r={(void*)(uintptr_t)a,n};return process_vm_readv(gpid,&l,1,&r,1,0)==(ssize_t)n;}
static uint64_t r64(uint64_t a){uint64_t v=0;if(!rd(a,&v,8))return 0;return v;}
static int findpid(const char*p){DIR*d=opendir("/proc");struct dirent*de;char path[64],buf[256];if(!d)return 0;while((de=readdir(d))){if(de->d_name[0]<'0'||de->d_name[0]>'9')continue;snprintf(path,sizeof path,"/proc/%s/cmdline",de->d_name);int fd=open(path,O_RDONLY);if(fd<0)continue;ssize_t n=read(fd,buf,255);close(fd);if(n<=0)continue;buf[n]=0;if(!strcmp(buf,p)){int x=atoi(de->d_name);closedir(d);return x;}}closedir(d);return 0;}
int main(void){
 gpid=findpid("com.axlebolt.standoff2"); if(!gpid){puts("nopid");return 1;}
 uint64_t cands[4]={0x73c24cd2e0ULL,0x73c0616db8ULL,0x73c7b121d0ULL,0x73c3267f18ULL};
 for(int c=0;c<4;c++){
  uint64_t p=cands[c];
  static float q[16]; if(!rd(p,q,64)){printf("0x%llx unreadable\n",(unsigned long long)p);continue;}
  printf("OBJ 0x%llx:",(unsigned long long)p);
  for(int j=0;j<8;j++) printf(" %.3f",q[j]);
  printf("\n");
 }
 // also dump 0x400 bytes of native transform as floats triples scan
 uint64_t nat=0x73c7b13f50ULL; static float t[256];
 if(rd(nat,t,sizeof t)){ for(int i=0;i+2<256;i++){ float a=t[i],b=t[i+1],d=t[i+2];
   if(isfinite(a)&&isfinite(b)&&isfinite(d)&&fabsf(a)>1.f&&fabsf(a)<500.f&&fabsf(b)>0.05f&&fabsf(b)<20.f&&fabsf(d)>1.f&&fabsf(d)<500.f)
     printf("TRIPLE +0x%03x %.3f %.3f %.3f\n",i*4,a,b,d); } }
 return 0;}
