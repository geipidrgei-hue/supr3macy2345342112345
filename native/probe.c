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
int main(int argc,char**argv){
 gpid=findpid("com.axlebolt.standoff2"); if(!gpid){puts("nopid");return 1;}
 char mp[64]; snprintf(mp,sizeof mp,"/proc/%d/maps",gpid); FILE*f=fopen(mp,"r"); char line[512]; uint64_t dummy;
 while(fgets(line,sizeof line,f)){unsigned long long s,e,off;char perms[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,perms,&off,nm);if(g<4)continue;if(strstr(nm,"libunity.so")&&off==0){if(rd(s+0xC3A65E8ULL,&dummy,8))gbase=s;}}
 fclose(f); printf("pid=%d base=0x%llx\n",gpid,(unsigned long long)gbase);
 uint64_t tp=r64(gbase+0xC3A65E8ULL+8*14791ULL); uint64_t k=r64(tp+8);
 printf("mtc klass=0x%llx\n",(unsigned long long)k);
 uint64_t hits[64]; int count=0;
 snprintf(mp,sizeof mp,"/proc/%d/maps",gpid); f=fopen(mp,"r");
 while(fgets(line,sizeof line,f)){unsigned long long s,e,off;char perms[8],nm[256]={0};int g=sscanf(line,"%llx-%llx %7s %llx %*s %*s %255[^\n]",&s,&e,perms,&off,nm);if(g<4)continue;if(perms[0]!='r'||perms[1]!='w')continue;if(strstr(nm,"/dev/"))continue;
  uint64_t len=e-s; if(len>0x2000000ULL) len=0x2000000ULL;
  for(uint64_t o=0;o+8<=len;o+=sizeof buf){size_t w=sizeof buf; if(o+w>len)w=len-o; if(!rd(s+o,buf,w))break;
   for(size_t i=0;i+8<=w;i+=8){uint64_t v=*(uint64_t*)(buf+i); if(v==k){ if(count<64) hits[count]=s+o+i; count++;}}
  }
 }
 fclose(f);
 printf("hits=%d\n",count);
 for(int h=0;h<count && h<8;h++){ uint64_t o=hits[h]; uint64_t go=r64(o+0x10);
  printf("hit%d obj=0x%llx go=0x%llx go0=0x%llx t30=0x%llx t40=0x%llx pb=0x%llx\n",h,(unsigned long long)o,(unsigned long long)go,(unsigned long long)r64(go),(unsigned long long)r64(o+0x30),(unsigned long long)r64(o+0x40),(unsigned long long)r64(o+0x50)); }
 uint64_t first=0;
 for(int h=0;h<count;h++){ uint64_t o=hits[h]; uint64_t go=r64(o+0x10); uint64_t t=r64(o+0x30);
   if(r64(go) && r64(t+8)) { first=o; printf("pick hit%d
",h); break; } }
 if(!first){puts("no valid");return 0;}
 for(int i=0;i<20;i++) printf("  +0x%02x = 0x%llx\n",i*8,(unsigned long long)r64(first+i*8));
 uint64_t go=r64(first+0x10);
 printf("go=0x%llx go0=0x%llx
",(unsigned long long)go,(unsigned long long)r64(go));
 uint64_t tw=r64(first+0x30), nat=r64(tw+8);
 printf("tw=0x%llx nat=0x%llx
",(unsigned long long)tw,(unsigned long long)nat);
 float fl[256];
 if(rd(nat,fl,sizeof fl)){
  for(int i=0;i<256;i++){ if(isfinite(fl[i]) && fabsf(fl[i])>1e-3f && fabsf(fl[i])<3000.f) printf("F +0x%03x %.4f
",i*4,fl[i]); }
 }
 uint64_t tw2=r64(first+0x40); printf("tw2=0x%llx nat2=0x%llx
",(unsigned long long)tw2,(unsigned long long)r64(tw2+8));
 float f2[64]; uint64_t n2=r64(tw2+8);
 if(n2 && rd(n2,f2,sizeof f2)){ for(int i=0;i<64;i++){ if(isfinite(f2[i]) && fabsf(f2[i])>1e-3f && fabsf(f2[i])<3000.f) printf("G +0x%03x %.4f
",i*4,f2[i]); } }
 return 0;}
