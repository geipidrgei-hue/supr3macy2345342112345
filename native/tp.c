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
static int gpid;
static int rd(uint64_t a,void*b,size_t n){struct iovec l={b,n},r={(void*)(uintptr_t)a,n};return process_vm_readv(gpid,&l,1,&r,1,0)==(ssize_t)n;}
static uint64_t r64(uint64_t a){uint64_t v=0;return rd(a,&v,8)?v:0;}
static int findpid(const char*p){DIR*d=opendir("/proc");struct dirent*de;char path[64],buf[256];if(!d)return 0;while((de=readdir(d))){if(de->d_name[0]<'0'||de->d_name[0]>'9')continue;snprintf(path,sizeof path,"/proc/%s/cmdline",de->d_name);int fd=open(path,O_RDONLY);if(fd<0)continue;ssize_t n=read(fd,buf,255);close(fd);if(n<=0)continue;buf[n]=0;if(!strcmp(buf,p)){int x=atoi(de->d_name);closedir(d);return x;}}closedir(d);return 0;}
int main(void){
 gpid=findpid("com.axlebolt.standoff2"); if(!gpid){puts("nopid");return 1;}
 uint64_t nat=0x73c7b13f50ULL;
 static uint64_t w[64]; rd(nat,w,512);
 for(int i=0;i<64;i++){uint64_t p=w[i]; if(p<0x7000000000ULL||p>0x7fffffffffULL||(p&7))continue;
  static float f[32]; if(!rd(p,f,128))continue;
  int good=0; for(int j=0;j<32;j++) if(isfinite(f[j])&&fabsf(f[j])>0.02f&&fabsf(f[j])<400.f) good++;
  if(good<2)continue;
  printf("PTR+0x%02x ->0x%llx:",i*8,(unsigned long long)p);
  for(int j=0;j<8;j++) printf(" %.2f",f[j]);
  printf("\n");
 }
 // also: scan whole heap for float3 close to cam head
 static unsigned char b[262144]; char mp[64];snprintf(mp,sizeof mp,"/proc/%d/maps",gpid);FILE*fp=fopen(mp,"r");char line[512];
 float CX=5.21f,CY=-2.85f,CZ=-9.46f; int hits=0;
 while(fgets(line,sizeof line,fp)&&hits<8){unsigned long long s,e,o;char pm[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,pm,&o,nm);if(g<4)continue;if(pm[0]!='r')continue;if(strstr(nm,".so")||strstr(nm,"apk"))continue;
  uint64_t len=e-s;if(len>0x8000000ULL)len=0x8000000ULL;
  for(uint64_t q=0;q+64<=len;q+=sizeof b){size_t w2=sizeof b;if(q+w2>len)w2=len-q;if(!rd(s+q,b,w2))break;
   for(size_t i=0;i+3<=w2/4;i++){float*x=(float*)(b+i*4);
    if(fabsf(x[0]-CX)>0.4f||fabsf(x[1]-CY)>2.5f||fabsf(x[2]-CZ)>0.4f)continue;
    printf("POS 0x%llx %.2f %.2f %.2f\n",(unsigned long long)(s+q+i*4),x[0],x[1],x[2]); if(++hits>=8)break;}
   if(hits>=8)break;}
 }
 fclose(fp);
 return 0;}
