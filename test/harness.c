/* Plays the Game Boy Camera's side of the printer protocol against the ROM in mGBA.
 * Usage: harness ROM [gap between bytes] [cycles per byte] */
#include <mgba/flags.h>
#include <mgba/gb/core.h>
#include <mgba/core/core.h>
#include <mgba/core/timing.h>
#include <mgba/core/log.h>
#include <mgba/internal/gb/gb.h>
#include <mgba/internal/gb/io.h>
#include <mgba-util/vfs.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct mCore* c; static struct GB* gb; static color_t* vb; static int late, GAP=400, BYTE=8192; static unsigned char ack, st;
static void nolog(struct mLogger*l,int a,enum mLogLevel b,const char*f,va_list v){}
static struct mLogger lg={.log=nolog};
static void run(int t){ uint32_t s=mTimingCurrentTime(c->timing); while((uint32_t)mTimingCurrentTime(c->timing)-s < (uint32_t)t) c->step(c); }
static void frames(int n){ while(n--) c->runFrame(c); }
static unsigned char xfer(unsigned char tx){
  if(!(gb->memory.io[GB_REG_SC]&0x80)) { late++; }
  unsigned char r=gb->memory.io[GB_REG_SB]; run(BYTE);
  gb->memory.io[GB_REG_SB]=tx; gb->memory.io[GB_REG_SC]&=~0x80; gb->memory.io[GB_REG_IF]|=8; GBUpdateIRQs(gb);
  run(GAP); return r; }
static int pkt(int cmd,int comp,const unsigned char*d,int n,int bad){ unsigned s=cmd+comp+(n&255)+(n>>8); int i;
  xfer(0x88);xfer(0x33);xfer(cmd);xfer(comp);xfer(n&255);xfer(n>>8);
  for(i=0;i<n;i++){s+=d[i];xfer(d[i]);} s+=bad; xfer(s&255);xfer(s>>8&255); ack=xfer(0); st=xfer(0); frames(1); return st; }
static void shot(const char*f){ frames(40); FILE*o=fopen(f,"wb"); fprintf(o,"P6 160 144 255\n"); for(int i=0;i<160*144;i++){unsigned p=vb[i]; unsigned char q[3]={p,p>>8,p>>16}; fwrite(q,1,3,o);} fclose(o);}
static void key(int k){ c->setKeys(c,k); frames(4); c->setKeys(c,0); frames(4);}
#define CHECK(x) do{ int ok_=(x); printf("%s  %s\n",ok_?"OK    ":"FAILED",#x); if(!ok_) fails++; }while(0)
static int fails;
static int print(const unsigned char*img,int n,int margins){ int i,p; 
  pkt(1,0,0,0,0); if(st) return st;
  for(i=0;i<n;i+=640){ pkt(4,0,img+i,640,0); if(ack!=0x81) return -1; }
  pkt(4,0,0,0,0); pkt(15,0,0,0,0); if(st!=8) return -2;
  unsigned char par[4]={1,margins,0xE4,0x40}; pkt(2,0,par,4,0);
  pkt(15,0,0,0,0); if(st!=6) return -3;
  for(p=0;p<400&&st==6;p++) pkt(15,0,0,0,0);
  return st; }
static void boot(const char*rom,const char*sav){
  c=GBCoreCreate(); c->init(c); mCoreInitConfig(c,0); unsigned w,h; c->desiredVideoDimensions(c,&w,&h); vb=calloc(256*256,sizeof(color_t)); c->setVideoBuffer(c,vb,160);
  c->loadROM(c,VFileOpen(rom,O_RDONLY)); c->loadSave(c,VFileOpen(sav,O_RDWR|O_CREAT)); c->reset(c); gb=c->board; frames(60); }
static void off(void){ mCoreConfigDeinit(&c->config); c->deinit(c); }
int main(int a,char**v){ mLogSetDefaultLogger(&lg); static unsigned char im[2][5760]; FILE*f;
  for(int i=0;i<2;i++){ char n[64]; sprintf(n,"build/in%d.2bpp",i); f=fopen(n,"rb"); fread(im[i],1,5760,f); fclose(f);}  
  remove("build/t.sav"); boot(v[1],"build/t.sav"); shot("build/s0.ppm");
  printf("cycles per frame: %d (expected 70224)\n",(int)c->frameCycles(c));
  if(a>2) GAP=atoi(v[2]); if(a>3) BYTE=atoi(v[3]);
  CHECK(pkt(15,0,0,0,0)==0 && ack==0x81);
  CHECK(print(im[0],5760,0x13)==4); shot("build/s1.ppm");
  CHECK(print(im[1],5760,0x10)==4);
  CHECK(print(im[0],3840,0x03)==4);
  pkt(1,0,0,0,0); CHECK(pkt(4,0,im[1],640,1)==1); CHECK(ack==0x81);
  /* aborted packet: must work again after a pause */
  xfer(0x88);xfer(0x33);xfer(4);xfer(0);xfer(0x80); frames(40);
  CHECK(print(im[1],5760,0x13)==4);
  { unsigned char z[4]={0xFF,0x33,0x01,0xAB}; unsigned char z2[5]={0xFE,0x33,0x01,0xAB,0xCD}; (void)z; pkt(1,0,0,0,0); CHECK(pkt(4,1,z2,5,0)==8); unsigned char par[4]={1,3,0xE4,0x40}; pkt(4,0,0,0,0); pkt(2,0,par,4,0); do pkt(15,0,0,0,0); while(st==6); CHECK(st==4);} 
  { frames(5); unsigned char*sr=gb->memory.sram; int o=512+4*5760,ok=1; for(int i=0;i<128;i++) ok&=sr[o+i]==0x33; ok&=sr[o+128]==0xAB&&sr[o+129]==0xCD&&sr[32+4*16+1]==130; CHECK(ok); }
  frames(60); key(1); shot("build/s2.ppm"); key(32); frames(40); key(32); frames(40); key(32); shot("build/s3.ppm");
  CHECK(print(im[0],5760,0x13)==4); /* print while the viewer is open */
  off(); boot(v[1],"build/t.sav"); shot("build/s4.ppm");
  int n=0; while(n<40 && print(im[n&1],5760,0x13)==4) n++; printf("more images until full: %d, status 0x%02x\n",n,st); CHECK(n==16 && st==0x40); shot("build/s5.ppm");
  printf("replies loaded too late: %d (GAP=%d BYTE=%d)\n",late,GAP,BYTE); CHECK(late==0);
  off(); boot(v[1],"build/t.sav"); { f=fopen("build/t.sav","rb"); FILE*g=fopen("build/full.sav","wb"); int ch; while((ch=getc(f))!=EOF) putc(ch,g); fclose(f); fclose(g);} 
  c->setKeys(c,12); frames(6); c->setKeys(c,0); frames(6); shot("build/s6.ppm"); key(1); shot("build/s7.ppm");
  printf("%d failed\n",fails); return fails; }
