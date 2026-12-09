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
static float CX=-5.2116f, CY=-9.4553f, CZ=2.8484f;
static uint64_t seen[20000]; static int nseen;
static int isseen(uint64_t p){for(int i=0;i<nseen;i++)if(seen[i]==p)return 1;return 0;}
static void probe(uint64_t base,int depth,int maxd,uint64_t origin,uint64_t path){
 static float v[64]; if(!rd(base,v,256))return;
 for(int j=0;j+2<64;j++){float a=v[j],b=v[j+1],c=v[j+2];
  if(!isfinite(a)||!isfinite(b)||!isfinite(c))continue;
  float dx=a-CX,dy=b-CY,dz=c-CZ; float d=sqrtf(dx*dx+dy*dy+dz*dz);
  if(d>0.15f&&d<6.f&&fabsf(dy)<3.5f)
   printf("HIT depth=%d at=0x%llx off=0x%x val=%.2f %.2f %.2f d=%.2f dy=%.2f from=0x%llx\n",depth,(unsigned long long)base,j*4,a,b,c,d,dy,(unsigned long long)path);
 }
 if(depth>=maxd)return;
 static uint64_t w[32]; if(!rd(base,w,256))return;
 for(int i=0;i<32;i++){uint64_t p=w[i]; if(p<0x7000000000ULL||p>0x7fffffffffULL||(p&7))continue;
   if(isseen(p))continue; if(nseen<20000)seen[nseen++]=p;
  probe(p,depth+1,maxd,origin,p);
 }
}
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
 uint64_t tw=r64(obj+0x30); uint64_t nat=r64(tw+8);
 printf("tw=0x%llx nat=0x%llx\n",(unsigned long long)tw,(unsigned long long)nat);
 seen[nseen++]=nat;
 probe(nat,0,3,nat,nat);
 return 0;}
