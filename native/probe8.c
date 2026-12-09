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
static int gpid; static uint64_t gbase;
static int rd(uint64_t a, void*b, size_t n){struct iovec l={b,n},r={(void*)(uintptr_t)a,n};return process_vm_readv(gpid,&l,1,&r,1,0)==(ssize_t)n;}
static uint64_t r64(uint64_t a){uint64_t v=0;if(!rd(a,&v,8))return 0;return v;}
static int findpid(const char*p){DIR*d=opendir("/proc");struct dirent*de;char path[64],buf[256];if(!d)return 0;while((de=readdir(d))){if(de->d_name[0]<'0'||de->d_name[0]>'9')continue;snprintf(path,sizeof path,"/proc/%s/cmdline",de->d_name);int fd=open(path,O_RDONLY);if(fd<0)continue;ssize_t n=read(fd,buf,255);close(fd);if(n<=0)continue;buf[n]=0;if(!strcmp(buf,p)){int x=atoi(de->d_name);closedir(d);return x;}}closedir(d);return 0;}
static unsigned char buf[262144];
int main(void){
 gpid=findpid("com.axlebolt.standoff2"); if(!gpid){puts("nopid");return 1;}
 char mp[64]; snprintf(mp,sizeof mp,"/proc/%d/maps",gpid); FILE*f=fopen(mp,"r"); char line[512]; uint64_t dummy;
 while(fgets(line,sizeof line,f)){unsigned long long s,e,off;char perms[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,perms,&off,nm);if(g<4)continue;if(strstr(nm,"libunity.so")&&off==0){if(rd(s+0xC3A65E8ULL,&dummy,8))gbase=s;}}
 fclose(f);
 uint64_t kc=r64(r64(gbase+0xC3A65E8ULL+8*8108ULL)+8);
 printf("kc=0x%llx\n",(unsigned long long)kc);
 int n=0;
 snprintf(mp,sizeof mp,"/proc/%d/maps",gpid); f=fopen(mp,"r");
 while(fgets(line,sizeof line,f)){unsigned long long s,e,off;char perms[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,perms,&off,nm);if(g<4)continue;if(perms[0]!='r'||perms[1]!='w')continue;
  uint64_t len=e-s; if(len>0x4000000ULL)len=0x4000000ULL;
  for(uint64_t o=0;o+8<=len;o+=sizeof buf){size_t w=sizeof buf; if(o+w>len)w=len-o; if(!rd(s+o,buf,w))break;
   for(size_t i=0;i+8<=w;i+=8){ if(*(uint64_t*)(buf+i)==kc){ uint64_t o2=s+o+i; uint64_t nat=r64(o2+0x10); if(nat&&n<20){ static float vm[16]; int ok=rd(nat+0x4e930,vm,64); printf("C%d obj=0x%llx nat=0x%llx ok=%d\n",n,(unsigned long long)o2,(unsigned long long)nat,ok); if(ok){printf("  v=%.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f\n",vm[0],vm[1],vm[2],vm[3],vm[4],vm[5],vm[6],vm[7],vm[8],vm[9],vm[10],vm[11],vm[12],vm[13],vm[14],vm[15]);} n++; } } }
   if(n>=20)break; }
 }
 fclose(f);
 return 0;}
