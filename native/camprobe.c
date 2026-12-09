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
static int vok(const float*m){
 for(int i=0;i<16;i++) if(!isfinite(m[i])) return 0;
 if(fabsf(m[3])>2e-3f||fabsf(m[7])>2e-3f||fabsf(m[11])>2e-3f||fabsf(m[15]-1)>2e-3f) return 0;
 for(int c=0;c<3;c++){float x=m[c*4],y=m[c*4+1],z=m[c*4+2];if(fabsf(sqrtf(x*x+y*y+z*z)-1)>3e-2f)return 0;}
 return 1;
}
int main(void){
 gpid=findpid("com.axlebolt.standoff2"); if(!gpid){puts("nopid");return 1;}
 char mp[64];snprintf(mp,sizeof mp,"/proc/%d/maps",gpid);FILE*f=fopen(mp,"r");char line[512];uint64_t d;
 while(fgets(line,sizeof line,f)){unsigned long long s,e,o;char pm[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,pm,&o,nm);if(g<4)continue;if(strstr(nm,"libunity.so")&&o==0&&rd(s+0xC3A65E8ULL,&d,8))gbase=s;}
 fclose(f);
 uint64_t kc=r64(r64(gbase+0xC3A65E8ULL+8*8108ULL)+8);
 snprintf(mp,sizeof mp,"/proc/%d/maps",gpid);f=fopen(mp,"r");
 while(fgets(line,sizeof line,f)){unsigned long long s,e,o;char pm[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,pm,&o,nm);if(g<4)continue;if(pm[0]!='r'||pm[1]!='w')continue;
  uint64_t len=e-s;if(len>0x2000000ULL)len=0x2000000ULL;
  for(uint64_t q=0;q+8<=len;q+=sizeof buf){size_t w=sizeof buf;if(q+w>len)w=len-q;if(!rd(s+q,buf,w))break;
   for(size_t i=0;i+8<=w;i+=8){if(*(uint64_t*)(buf+i)!=kc)continue;uint64_t obj=s+q+i;uint64_t nat=r64(obj+0x10);if(!nat)continue;
    printf("OBJ 0x%llx NAT 0x%llx\n",(unsigned long long)obj,(unsigned long long)nat);
    static float blk[0x20000/4];size_t bn=0x20000;
    if(!rd(nat,blk,bn))continue;
    for(size_t k=0;k+16<bn/4;k+=4){ if(vok(blk+k)) printf("  VIEW +0x%zx %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f\n",k*4,blk[k],blk[k+1],blk[k+2],blk[k+3],blk[k+4],blk[k+5],blk[k+6],blk[k+7],blk[k+8],blk[k+9],blk[k+10],blk[k+11],blk[k+12],blk[k+13],blk[k+14],blk[k+15]); }
   }}
  }
 fclose(f);return 0;}
