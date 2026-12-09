#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>
#include <dirent.h>
#include <sys/uio.h>
static int gpid; static uint64_t gbase;
static int rd(uint64_t a,void*b,size_t n){struct iovec l={b,n},r={(void*)(uintptr_t)a,n};return process_vm_readv(gpid,&l,1,&r,1,0)==(ssize_t)n;}
static uint64_t r64(uint64_t a){uint64_t v=0;return rd(a,&v,8)?v:0;}
static int findpid(const char*p){DIR*d=opendir("/proc");struct dirent*de;char path[64],buf[256];if(!d)return 0;while((de=readdir(d))){if(de->d_name[0]<'0'||de->d_name[0]>'9')continue;snprintf(path,sizeof path,"/proc/%s/cmdline",de->d_name);int fd=open(path,O_RDONLY);if(fd<0)continue;ssize_t n=read(fd,buf,255);close(fd);if(n<=0)continue;buf[n]=0;if(!strcmp(buf,p)){int x=atoi(de->d_name);closedir(d);return x;}}closedir(d);return 0;}
static unsigned char buf[262144];
int main(void){
 gpid=findpid("com.axlebolt.standoff2"); if(!gpid){puts("nopid");return 1;}
 char mp[64];snprintf(mp,sizeof mp,"/proc/%d/maps",gpid);FILE*f=fopen(mp,"r");char line[512];uint64_t d;
 while(fgets(line,sizeof line,f)){unsigned long long s,e,o;char pm[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,pm,&o,nm);if(g<4)continue;if(strstr(nm,"libunity.so")&&o==0&&rd(s+0xC3A65E8ULL,&d,8))gbase=s;}
 fclose(f);
 uint64_t kc=r64(r64(gbase+0xC3A65E8ULL+8*8108ULL)+8);
 uint64_t lo=0x6b9007e000ULL, hi=0x6b90083000ULL;
 int n=0;
 snprintf(mp,sizeof mp,"/proc/%d/maps",gpid);f=fopen(mp,"r");
 while(fgets(line,sizeof line,f)){unsigned long long s,e,o;char pm[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,pm,&o,nm);if(g<4)continue;if(pm[0]!='r')continue;
  uint64_t len=e-s;if(len>0x4000000ULL)len=0x4000000ULL;
  for(uint64_t q=0;q+8<=len;q+=sizeof buf){size_t w=sizeof buf;if(q+w>len)w=len-q;if(!rd(s+q,buf,w))break;
   for(size_t i=0;i+8<=w;i+=8){uint64_t v=*(uint64_t*)(buf+i); if(v<lo||v>hi)continue;
    uint64_t at=s+q+i; printf("REF 0x%llx -> 0x%llx  ctx:",(unsigned long long)at,(unsigned long long)v);
    for(int k=-2;k<=2;k++){uint64_t wv=0;if(rd(at+k*8,&wv,8))printf(" 0x%llx",(unsigned long long)wv);}
    printf("  k@0x%llx\n",(unsigned long long)(r64(at-(at&0xff))));
    if(++n>=25)goto done; }
  }
 }
done:
 fclose(f);return 0;}
