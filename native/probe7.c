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
 // find camera obj
 uint64_t camobj=0;
 snprintf(mp,sizeof mp,"/proc/%d/maps",gpid); f=fopen(mp,"r");
 while(fgets(line,sizeof line,f)&&!camobj){unsigned long long s,e,off;char perms[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,perms,&off,nm);if(g<4)continue;if(perms[0]!='r'||perms[1]!='w')continue;
  uint64_t len=e-s; if(len>0x4000000ULL)len=0x4000000ULL;
  for(uint64_t o=0;o+8<=len;o+=sizeof buf){size_t w=sizeof buf; if(o+w>len)w=len-o; if(!rd(s+o,buf,w))break;
   for(size_t i=0;i+8<=w;i+=8){ if(*(uint64_t*)(buf+i)==kc){ uint64_t o2=s+o+i; uint64_t nat=r64(o2+0x10); if(nat){ static float vm[16]; if(rd(nat+0x4e930,vm,64)&&fabsf(vm[15]-1.f)<1e-3f&&fabsf(vm[11])<1e-3f){camobj=o2;break;} } } }
   if(camobj)break; }
 }
 fclose(f);
 printf("camobj=0x%llx\n",(unsigned long long)camobj);
 if(!camobj)return 0;
 uint64_t cnat=r64(camobj+0x10); static float vm[16]; rd(cnat+0x4e930,vm,64);
 float cx=-(vm[0]*vm[12]+vm[1]*vm[13]+vm[2]*vm[14]);
 float cy=-(vm[4]*vm[12]+vm[5]*vm[13]+vm[6]*vm[14]);
 float cz=-(vm[8]*vm[12]+vm[9]*vm[13]+vm[10]*vm[14]);
 printf("cam %.2f %.2f %.2f\n",cx,cy,cz);
 // local mtc -> transform native, BFS 2 levels, look for triples near cam
 uint64_t km=r64(r64(gbase+0xC3A65E8ULL+8*14791ULL)+8);
 uint64_t mo=0;
 snprintf(mp,sizeof mp,"/proc/%d/maps",gpid); f=fopen(mp,"r");
 while(fgets(line,sizeof line,f)&&!mo){unsigned long long s,e,off;char perms[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,perms,&off,nm);if(g<4)continue;if(perms[0]!='r'||perms[1]!='w')continue;
  uint64_t len=e-s; if(len>0x4000000ULL)len=0x4000000ULL;
  for(uint64_t o=0;o+8<=len;o+=sizeof buf){size_t w=sizeof buf; if(o+w>len)w=len-o; if(!rd(s+o,buf,w))break;
   for(size_t i=0;i+8<=w;i+=8){ if(*(uint64_t*)(buf+i)==km){ uint64_t o2=s+o+i; if(r64(r64(o2+0x10))&&r64(r64(o2+0x30)+8)){mo=o2;break;} } }
   if(mo)break; }
 }
 fclose(f);
 printf("mtc=0x%llx\n",(unsigned long long)mo);
 if(!mo)return 0;
 uint64_t nat=r64(r64(mo+0x30)+8);
 static uint64_t w[64]; rd(nat,w,512);
 uint64_t seen[256]; int ns=0;
 for(int i=0;i<64;i++){ uint64_t p=w[i]; if(p<0x7000000000ULL||p>0x7fffffffffULL||(p&7))continue;
  for(int lvl=0;lvl<2;lvl++){
   uint64_t q=p; if(lvl) { q=r64(p); if(q<0x7000000000ULL||q>0x7fffffffffULL||(q&7))continue; }
   static float t[64]; if(!rd(q,t,256))continue;
   for(int j=0;j+2<64;j++){ float a=t[j],b=t[j+1],d=t[j+2];
     if(!isfinite(a)||!isfinite(b)||!isfinite(d))continue;
     float dx=a-cx,dy=b-cy,dz=d-cz; float dist=sqrtf(dx*dx+dy*dy+dz*dz);
     if(dist>0.2f&&dist<8.f) printf("HIT lvl%d src=+0x%02x obj=0x%llx off=+0x%03x %.3f %.3f %.3f dist=%.2f dy=%.2f\n",lvl,i*8,(unsigned long long)q,j*4,a,b,d,dist,b-cy);
   }
  }
 }
 return 0;}
