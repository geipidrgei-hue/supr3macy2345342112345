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
static int findpid(const char*p){DIR*d=opendir("/proc");struct dirent*de;char path[64],buf[256];if(!d)return 0;while((de=readdir(d))){if(de->d_name[0]<'0'||de->d_name[0]>'9')continue;snprintf(path,sizeof path,"/proc/%s/cmdline",de->d_name);int fd=open(path,O_RDONLY);if(fd<0)continue;ssize_t n=read(fd,buf,255);close(fd);if(n<=0)continue;buf[n]=0;if(!strcmp(buf,p)){int x=atoi(de->d_name);closedir(d);return x;}}closedir(d);return 0;}
static int vok(const float*m,float*pos){
 for(int i=0;i<16;i++) if(!isfinite(m[i])) return 0;
 if(fabsf(m[3])>2e-3f||fabsf(m[7])>2e-3f||fabsf(m[11])>2e-3f||fabsf(m[15]-1)>2e-3f) return 0;
 for(int c=0;c<3;c++){float x=m[c*4],y=m[c*4+1],z=m[c*4+2];if(fabsf(sqrtf(x*x+y*y+z*z)-1)>2e-2f)return 0;}
 if(fabsf(m[0]*m[4]+m[1]*m[5]+m[2]*m[6])>2e-2f)return 0;
 if(fabsf(m[0]*m[8]+m[1]*m[9]+m[2]*m[10])>2e-2f)return 0;
 if(fabsf(m[4]*m[8]+m[5]*m[9]+m[6]*m[10])>2e-2f)return 0;
 float t[3]={m[12],m[13],m[14]};
 pos[0]=-(m[0]*t[0]+m[1]*t[1]+m[2]*t[2]);
 pos[1]=-(m[4]*t[0]+m[5]*t[1]+m[6]*t[2]);
 pos[2]=-(m[8]*t[0]+m[9]*t[1]+m[10]*t[2]);
 if(fabsf(pos[0])>20000||fabsf(pos[1])>20000||fabsf(pos[2])>20000) return 0;
 return 1;
}
int main(void){
 gpid=findpid("com.axlebolt.standoff2"); if(!gpid){puts("nopid");return 1;}
 char mp[64];snprintf(mp,sizeof mp,"/proc/%d/maps",gpid);FILE*f=fopen(mp,"r");char line[512];
 static float buf[0x200000/4]; int hits=0;
 while(fgets(line,sizeof line,f)){unsigned long long s,e,o;char pm[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,pm,&o,nm);if(g<4)continue;
  if(pm[0]!='r')continue; if(strstr(nm,"/dev/")||strstr(nm,"apk")||strstr(nm,"dex")||strstr(nm,".so")&&!strstr(nm,"libunity")) continue;
  uint64_t len=e-s; if(len>0x4000000ULL) len=0x4000000ULL;
  for(uint64_t q=0;q+64<=len;q+=sizeof buf){size_t w=sizeof buf;if(q+w>len)w=len-q;if(w<64)break;if(!rd(s+q,buf,w))break;
   for(size_t i=0;i+16<=w/4;i+=1){float p[3]; if(!vok(buf+i,p))continue;
    printf("VM 0x%llx off=0x%llx pos=%.2f %.2f %.2f\n",(unsigned long long)(s+q+i*4),(unsigned long long)q+i*4,p[0],p[1],p[2]); if(++hits>=12)goto done; }
  }
 }
done:
 fclose(f);printf("hits=%d\n",hits);return 0;}
