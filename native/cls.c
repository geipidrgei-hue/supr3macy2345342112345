#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/uio.h>
static int gpid; static uint64_t gbase;
static int rd(uint64_t a,void*b,size_t n){struct iovec l={b,n},r={(void*)(uintptr_t)a,n};return process_vm_readv(gpid,&l,1,&r,1,0)==(ssize_t)n;}
static uint64_t r64(uint64_t a){uint64_t v=0;return rd(a,&v,8)?v:0;}
static int findpid(const char*p){DIR*d=opendir("/proc");struct dirent*de;char path[64],buf[256];if(!d)return 0;while((de=readdir(d))){if(de->d_name[0]<'0'||de->d_name[0]>'9')continue;snprintf(path,sizeof path,"/proc/%s/cmdline",de->d_name);int fd=open(path,O_RDONLY);if(fd<0)continue;ssize_t n=read(fd,buf,255);close(fd);if(n<=0)continue;buf[n]=0;if(!strcmp(buf,p)){int x=atoi(de->d_name);closedir(d);return x;}}closedir(d);return 0;}
static uint64_t KT[200000]; static int KI[200000]; static int nk;
static int klookup(uint64_t k){for(int i=0;i<nk;i++) if(KT[i]==k) return KI[i]; return -1;}
static unsigned char *buf;
int main(void){
 gpid=findpid("com.axlebolt.standoff2"); if(!gpid){puts("nopid");return 1;}
 char mp[64];snprintf(mp,sizeof mp,"/proc/%d/maps",gpid);FILE*f=fopen(mp,"r");char line[512];uint64_t d;
 while(fgets(line,sizeof line,f)){unsigned long long s,e,o;char pm[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,pm,&o,nm);if(g<4)continue;if(strstr(nm,"libunity.so")&&o==0&&rd(s+0xC3A65E8ULL,&d,8))gbase=s;}
 fclose(f);
 for(int idx=1;idx<120000 && nk<200000;idx++){
  uint64_t tp=r64(gbase+0xC3A65E8ULL+8ULL*idx); if(!tp)continue;
  uint64_t k=r64(tp+8); if(k<0x7000000000ULL||k>0x7fffffffffULL)continue;
  if(klookup(k)>=0)continue; KT[nk]=k; KI[nk]=idx; nk++;
 }
 printf("klasses=%d\n",nk);
 static uint32_t cnt[200000];
 buf=malloc(1<<20);
 snprintf(mp,sizeof mp,"/proc/%d/maps",gpid);f=fopen(mp,"r");
 while(fgets(line,sizeof line,f)){unsigned long long s,e,o;char pm[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,pm,&o,nm);if(g<4)continue;if(pm[0]!='r'||pm[1]!='w')continue;if(strstr(nm,"/dev/"))continue;
  uint64_t len=e-s; if(len>0x20000000ULL)len=0x20000000ULL;
  for(uint64_t q=0;q+8<=len;q+=1<<20){size_t w=1<<20;if(q+w>len)w=len-q;if(!rd(s+q,buf,w))break;
   for(size_t i=0;i+8<=w;i+=8){uint64_t v=*(uint64_t*)(buf+i); if(v<0x7000000000ULL||v>0x7fffffffffULL)continue;
    int idx=klookup(v); if(idx>=0&&cnt[idx]<60000)cnt[idx]++; }
  }
 }
 fclose(f);
 for(int pass=0;pass<12;pass++){int best=-1;uint32_t bc=0;
  for(int i=0;i<nk;i++) if(cnt[i]>bc&&cnt[i]<300){bc=cnt[i];best=i;}
  if(best<0||bc<2)break;
  printf("idx=%d count=%u klass=0x%llx\n",KI[best],bc,(unsigned long long)KT[best]);
  cnt[best]=0;
 }
 return 0;}
