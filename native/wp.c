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
 uint64_t k=r64(r64(gbase+0xC3A65E8ULL+8*14791ULL)+8);
 uint64_t obj=0;
 snprintf(mp,sizeof mp,"/proc/%d/maps",gpid);f=fopen(mp,"r");
 while(fgets(line,sizeof line,f)&&!obj){unsigned long long s,e,o;char pm[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,pm,&o,nm);if(g<4)continue;if(pm[0]!='r'||pm[1]!='w')continue;
  uint64_t len=e-s;if(len>0x1000000ULL)len=0x1000000ULL;
  for(uint64_t q=0;q+8<=len;q+=sizeof buf){size_t w=sizeof buf;if(q+w>len)w=len-q;if(!rd(s+q,buf,w))break;
   for(size_t i=0;i+8<=w;i+=8){if(*(uint64_t*)(buf+i)==k){uint64_t o2=s+q+i; if(r64(r64(o2+0x10))&&r64(r64(o2+0x30)+8)){obj=o2;break;}}}
   if(obj)break;}
 }
 fclose(f);
 printf("mtc=0x%llx\n",(unsigned long long)obj);
 if(!obj)return 0;
 int offs[8]={0x30,0x40,0x50,0x60,0x70,0x80,0x90,0xa0};
 for(int n=0;n<8;n++){uint64_t wr=r64(obj+offs[n]); if(!wr)continue; uint64_t nat=r64(wr+8); if(!nat)nat=r64(wr+0x10);
  static float v[256]; if(!nat||!rd(nat,v,1024)){printf("W+0x%x wr=0x%llx none\n",offs[n],(unsigned long long)wr);continue;}
  printf("W+0x%x wr=0x%llx nat=0x%llx:",offs[n],(unsigned long long)wr,(unsigned long long)nat);
  for(int j=0;j+2<256;j++){float a=v[j],b=v[j+1],c=v[j+2];
   if(!isfinite(a)||!isfinite(b)||!isfinite(c))continue;
   if(fabsf(a)>200.f||fabsf(b)>200.f||fabsf(c)>200.f)continue;
   float s2=fabsf(a)+fabsf(b)+fabsf(c);
   if(s2<0.5f||s2>400.f)continue;
   printf(" [%d]%.1f,%.1f,%.1f",j,a,b,c);}
  printf("\n");
 }
 return 0;}
