// How steady is steady: feeds made-up motion-chip readings through the game's own steadiness code and
// plays whole catches with different hands. The readings have what a real hand and the POOM's chip
// (LSM6DS3TR-C) have: a resting offset, noise, the chip's slow filter, a slow sway, a 9 a second
// tremor, a twitch now and then, and a knock from every press of A.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/sigmon_core.c"
/* most tests start past the question about flashing, with the lights on */
static void past_ask(sm_game_t *g, const sm_save_t *s, uint32_t seed, uint32_t now) { sm_init(g, s, seed, now); if (g->screen == SC_ASK) { g->save.lights = LT_MEDIUM; g->screen = SC_TITLE; } }
#define sm_init past_ask
static float gs(void){ float u=(rand()+1.f)/(RAND_MAX+2.f),v=(rand()+1.f)/(RAND_MAX+2.f); return sqrtf(-2*logf(u))*cosf(6.28318f*v);}
static sm_game_t G; static sm_steady_t S; static uint32_t T=1000; static int fails=0; static float lag[3],sway[3],tw; static float ph;
typedef struct { const char *n; float noise_g, noise_a, sway, tremor, twitch; float walk; } hand_t;
static const hand_t H[] = {
  {"on a table",            .06f, 1, 0,   0,   0,  0},
  {"very steady hand",      .12f, 2, .5f, .5f, 0,  0},
  {"normal hand",           .12f, 2, 1.3f,1.2f,.06f,0},
  {"shaky hand",            .12f, 2, 2.2f,2.6f,.10f,0},
  {"noisy chip, normal hand",.9f, 9, 1.3f,1.2f,.06f,0},
  {"fidgeting",             .12f, 2, 6,   3,   .6f, 0},
  {"walking",               .12f, 2, 8,   3,   .1f, 1} };
enum { TABLE, STILL, NORMAL, SHAKY, NOISY, FIDGET, WALK, HANDS };
static const float OFF[3]={2.5f,-3.f,1.5f};
static float knock;
static float sample(const hand_t*h){ float a[3],w[3]; ph+=6.28318f*9*.04f*(1+.1f*gs()); if((rand()%1000)/1000.f<h->twitch*.04f*5) tw=14+6*gs(); tw*=.55f; knock*=.35f;
  const float st=h->walk?sinf(T*.0115f):0, bump=h->walk?(st>.8f?260.f:-40.f):0;
  for(int k=0;k<3;k++){ sway[k]+=-sway[k]*.12f+gs()*h->sway*.5f; float r=OFF[k]+sway[k]+h->tremor*1.4f*sinf(ph+k*2)+gs()*h->noise_g+tw*(k==1?1:.4f)+knock*(k==0?1:.6f)*(rand()&1?1:-1)+h->walk*18*st*(k==2?1:.6f);
    lag[k]+=(r-lag[k])*.065f; w[k]=r-lag[k]; a[k]=(k==2?1000.f+bump:0.f)+gs()*h->noise_a+sway[k]*1.2f+h->tremor*2*sinf(ph+k)+tw*3+knock*4; }
  const float m=sm_steady(&S,a,w); G.on_table=S.table; return m; }
static void step(const hand_t*h){ T+=40; sm_motion(&G,sample(h)); sm_tick(&G,T); G.tone_count=0; }
static void reset(void){ memset(&S,0,sizeof S); memset(lag,0,sizeof lag); memset(sway,0,sizeof sway); tw=knock=0; }
/* hunt with one hand, catch with another. Returns scanned %; also the average steady score and caught % */
static int play(int hunt,int hold,int rar,float*score,int*got){ static const int ty[5]={SM_ROUTLET,SM_INKLET,SM_VROOMY,SM_FLIPPO,SM_HACKLE}; int ok=0,c=0,N=200; float pts=0; const int t=ty[rar];
  static const float pps[5]={3.6f,4.1f,4.8f,5.3f,6.0f};
  for(int tr=0;tr<N;tr++){ sm_init(&G,0,(uint32_t)tr+1,T); G.save.seen_help=1; reset(); go(&G,SC_RADAR); G.next_ms=T+9000000u; for(int i=0;i<500;i++) step(&H[hunt]);
    sm_sighting_t s={(uint32_t)(tr*977+5),(uint8_t)t,s_types[t].radio,1,-40}; while(!holds_beast(&G,s.id,s.type)) s.id++; G.next_ms=T; for(int i=0;i<60&&(!target_ok(&G)||i<20);i++){ sm_sight(&G,&s); step(&H[hunt]);} sm_button(&G,SM_BTN_A);
    while(G.screen==SC_ENCOUNTER&&G.enc_phase<PH_INTRO) step(&H[hold]);
    if(G.screen!=SC_ENCOUNTER) continue;
    ok++; while(G.screen==SC_ENCOUNTER&&G.enc_phase==PH_INTRO) step(&H[hold]);
    float due=0; while(G.screen==SC_ENCOUNTER){ due+=pps[rar]*.04f*(1+.3f*gs()); if(due>=1){ due-=1; knock=16+5*gs(); sm_press(&G,SM_BTN_A,T,false);} step(&H[hold]); }
    if(G.screen==SC_CAUGHT){ c++; pts+=G.enc_pts[1]; } }
  *score=c?pts/c:0; *got=100*c/N; return 100*ok/N; }
static void need(int v,int lo,int hi,const char*w){ if(v<lo||v>hi){ printf("    FAIL %s: %d, wanted %d to %d\n",w,v,lo,hi); fails++; } }
int main(void){
 printf("what each hand reads, and the stillness the game learns for it in 60 seconds of hunting\n");
 for(int h=0;h<HANDS;h++){ sm_init(&G,0,1,T); G.save.seen_help=1; reset(); go(&G,SC_RADAR); G.next_ms=T+9000000u; float m=0; for(int i=0;i<1500;i++){ step(&H[h]); m+=G.shake; } printf("  %-24s reads %5.1f, learned %.1f\n",H[h].n,m/1500,hand_of(&G)); }
 static const char*R[5]={"common","uncommon","rare","epic","legend"};
 printf("\nwhole catches: got past the scan / caught / steady score out of 10\n  %-24s","");for(int r=0;r<5;r++)printf("%-19s",R[r]);puts("");
 static int sc[HANDS][5],ct[HANDS][5]; static float st[HANDS][5];
 for(int h=0;h<HANDS;h++){ printf("  %-24s",H[h].n); for(int r=0;r<5;r++){ sc[h][r]=play(h,h,r,&st[h][r],&ct[h][r]); char b[32]; snprintf(b,32,"%3d%% %3d%% %4.1f",sc[h][r],ct[h][r],st[h][r]); printf("%-19s",b);} puts(""); }
 float x; int y; const int wn=play(WALK,NORMAL,0,&x,&y); printf("walked the whole hunt, then held still (common): scan %d%%, score %.1f\n",wn,x); need(wn,97,100,"walk then hold");
 const int fk=play(FIDGET,FIDGET,4,&x,&y), fn=play(NORMAL,FIDGET,4,&x,&y); printf("fidgeting on purpose while hunting a legend: scan %d%% (without the trick %d%%)\n",fk,fn); need(fk,0,25,"the fidget trick");
 for(int r=0;r<5;r++){ need(sc[STILL][r],97,100,"very steady"); need(ct[WALK][r],0,0,"walking"); need(ct[STILL][r],90,100,"very steady caught"); }
 for(int r=0;r<5;r++){ need((int)(st[TABLE][r]*10),40,50,"a table earns half"); need((int)(st[STILL][r]*10),95,100,"a very steady hand earns it all"); }
 need(sc[NORMAL][0],97,100,"normal common"); need(sc[NORMAL][4],75,100,"normal legend"); need(sc[SHAKY][0],92,100,"shaky common"); need(sc[SHAKY][4],40,100,"shaky legend"); need(sc[NOISY][0],95,100,"noisy chip"); need(sc[NOISY][4],70,100,"noisy chip legend");
 need((int)(st[NORMAL][0]*10),0,95,"a normal hand isn't a free 10"); need((int)(st[NORMAL][4]*10),0,80,"a legend isn't a free 10");
 /* a wrong resting reading puts itself right */
 for(int d=5;d<=40;d+=5){ sm_init(&G,0,1,T); reset(); for(int i=0;i<60;i++){ float a[3]={0,0,1000},w[3]={OFF[0],OFF[1],OFF[2]+d}; T+=40; sm_motion(&G,sm_steady(&S,a,w)); } int mv=0; for(int i=0;i<500;i++){ step(&H[STILL]); mv+=G.shake>calm_line(&G,0);} need(100*mv/500,0,14,"opened while turning"); }
 S.last=35; float m=0; for(int i=0;i<10;i++) m=sm_steady_missed(&S); if(m<30)fails++; for(int i=0;i<20;i++) m=sm_steady_missed(&S); if(m!=0||S.missed<SM_STEADY_LOST)fails++;
 printf(fails?"%d FAILED\n":"ALL OK\n",fails); return fails!=0; }
