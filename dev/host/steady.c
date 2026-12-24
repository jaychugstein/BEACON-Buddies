// How steady is steady (0.9.9): plays whole catches with different hands, feeding made-up motion-chip
// readings through the game's own code. Step 1 of a catch is a dot kept in a circle by holding the
// POOM steady, so each hand here has a way it tips: a slow sway, a 9 a second tremor, a twitch now and
// then, a knock from every press of A, and for walking, the tip and the shove of every footstep. A player
// watches the dot and tips it back, a little late, like a person does. The chip's readings also have a
// resting offset and noise.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/sigmon_core.c"
/* most tests start past the question about flashing, with the lights on */
static void past_ask(sm_game_t *g, const sm_save_t *s, uint32_t seed, uint32_t now) { sm_init(g, s, seed, now); if (g->screen == SC_ASK) { g->save.lights = LT_MEDIUM; g->screen = SC_TITLE; } }
#define sm_init past_ask
static float gs(void){ float u=(rand()+1.f)/(RAND_MAX+2.f),v=(rand()+1.f)/(RAND_MAX+2.f); return sqrtf(-2*logf(u))*cosf(6.28318f*v);}
static sm_game_t G; static sm_steady_t S; static uint32_t T=1000; static int fails=0;
typedef struct { const char *n; float noise, sway, tremor, twitch, walk, swing; int steer; float table; } hand_t;
static const hand_t H[] = {
  {"on a table",               .3f, 0,    0,   0,   0, 0,  0, 1},
  {"very steady hand",         .3f, .25f, .3f, 0,   0, 0,  1, 0},
  {"normal hand",              .3f, .6f,  .6f, .05f,0, 0,  1, 0},
  {"shaky hand",               .3f, 1.0f, 1.4f,.10f,0, 0,  1, 0},
  {"noisy chip, normal hand",  3.f, .6f,  .6f, .05f,0, 0,  1, 0},
  {"walking along",            .3f, .8f,  .6f, .05f,1, 0,  1, 0},
  {"walking briskly",          .3f, 1.1f, .8f, .08f,1.8f,0,1, 0},
  {"not looking at the dot",   .3f, .6f,  .6f, .05f,0, 0,  0, 0},
  {"swinging it about",        .3f, .6f,  .6f, .05f,1, 1,  1, 0} };
enum { TABLE, STILL, NORMAL, SHAKY, NOISY, WALK, BRISK, BLIND, SWING, HANDS };
static const float OFF[3]={2.5f,-3.f,1.5f};
/* the hand's state: degrees tipped (roll: right side down, pitch: top down), how it's drifting, the player's correction */
static float roll, pitch, sr, sp, cr, cp, tw, knock, ph, wph; static float seen_x[8], seen_y[8]; static int seen_i;
static void reset(void){ memset(&S,0,sizeof S); roll=pitch=sr=sp=cr=cp=tw=knock=ph=wph=0; memset(seen_x,0,sizeof seen_x); memset(seen_y,0,sizeof seen_y); seen_i=0; }
static void sample(const hand_t*h){
  const float dt=.04f; float a[3],w[3];
  ph+=6.28318f*9*dt*(1+.1f*gs()); wph+=6.28318f*(1.8f+.2f*h->walk)*dt;
  if(rand()%1000<(int)(h->twitch*1000*dt)) tw=(4+2*gs())*(rand()&1?1:-1);
  tw*=.7f; knock*=.4f;
  /* the player sees the dot a quarter second late and tips it back */
  if(h->steer){ const int old=(seen_i+2)&7; cr-=.10f*seen_x[old]; cp+=.10f*seen_y[old]; cr*=.995f; cp*=.995f; }
  seen_x[seen_i&7]=G.aim_x; seen_y[seen_i&7]=G.aim_y; seen_i++;
  sr+=-sr*.03f+gs()*h->sway*.35f; sp+=-sp*.03f+gs()*h->sway*.35f;
  const float step=sinf(wph), swing=h->swing*35*sinf(wph*.55f);
  const float r0=roll, p0=pitch;
  roll=h->table?0:(cr+sr+h->tremor*sinf(ph)+tw+knock+h->walk*2.5f*step+swing);
  pitch=h->table?0:(cp+sp+h->tremor*cosf(ph*1.1f)+tw*.5f+h->walk*3.f*sinf(wph*2)+swing*.4f);
  const float R=roll*.0174533f, P=pitch*.0174533f;
  /* the pull it reads: gravity tipped by the hand, plus the shoves of walking */
  a[0]=-1000*sinf(R)*cosf(P)+h->walk*110*step+gs()*h->noise*3;
  a[1]=-1000*sinf(P)+h->walk*60*sinf(wph*2)+gs()*h->noise*3;
  a[2]=1000*cosf(R)*cosf(P)+h->walk*230*sinf(wph*2)+gs()*h->noise*3;
  for(int k=0;k<3;k++) w[k]=OFF[k]+gs()*h->noise*.4f;
  w[0]+=(roll-r0)/dt*.05f; w[1]+=(pitch-p0)/dt*.05f;
  const float m=sm_steady(&S,a,w); G.on_table=S.table; sm_motion(&G,m); sm_tilt(&G,S.lp); }
static void step(const hand_t*h){ T+=40; sample(h); sm_tick(&G,T); G.tone_count=0; }
/* hunt with one hand, catch with another, tapping A this many times a second.
   Returns how many of N got past step 1; also the average steady score and how many were caught */
static int play(int hunt,int hold,int rar,float pps,float*score,int*got){ static const int ty[5]={SM_ROUTLET,SM_INKLET,SM_VROOMY,SM_FLIPPO,SM_HACKLE}; int ok=0,c=0,N=200; float pts=0; const int t=ty[rar];
  for(int tr=0;tr<N;tr++){ sm_init(&G,0,(uint32_t)tr+1,T); G.save.seen_help=1; reset(); go(&G,SC_RADAR); G.next_ms=T+9000000u; for(int i=0;i<250;i++) step(&H[hunt]);
    sm_sighting_t s={(uint32_t)(tr*977+5),(uint8_t)t,s_types[t].radio,1,-40}; while(!holds_beast(&G,s.id,s.type)) s.id++; G.next_ms=T; for(int i=0;i<60&&(!target_ok(&G)||i<20);i++){ sm_sight(&G,&s); step(&H[hunt]);} knock=3; sm_button(&G,SM_BTN_A);
    while(G.screen==SC_ENCOUNTER&&G.enc_phase<PH_INTRO) step(&H[hold]);
    if(G.screen!=SC_ENCOUNTER) continue;
    ok++; float due=0;
    while(G.screen==SC_ENCOUNTER){ if(G.enc_phase==PH_MASH||(G.enc_phase==PH_INTRO&&T-G.enc_phase_ms>900)){ due+=pps*.04f*(1+.3f*gs()); if(due>=1){ due-=1; knock=2+gs(); sm_press(&G,SM_BTN_A,T,false);} } step(&H[hold]); }
    if(G.screen==SC_CAUGHT){ c++; pts+=G.enc_pts[1]; } }
  *score=c?pts/c:0; *got=100*c/N; return 100*ok/N; }
static void need(int v,int lo,int hi,const char*w){ if(v<lo||v>hi){ printf("    FAIL %s: %d, wanted %d to %d\n",w,v,lo,hi); fails++; } }
int main(void){
 /* which way the dot goes */
 sm_init(&G,0,1,T); reset(); go(&G,SC_HELP); G.help_page=HELP_TRY; G.imu_ok=true;
 { float a[3]={0,0,1000}; sm_tilt(&G,a); sm_tick(&G,T+=40); const float R=5*.0174533f; float b[3]={-1000*sinf(R),0,1000*cosf(R)}; sm_tilt(&G,b); sm_tick(&G,T+=40);
   printf("tip the right side down 5 degrees: dot %.1f right, %.1f down\n",G.aim_x,G.aim_y); need(G.aim_x>4.5f&&G.aim_x<5.5f&&fabsf(G.aim_y)<.3f,1,1,"tip right, dot rolls right");
   sm_tilt(&G,a); sm_tick(&G,T+=4000); float c[3]={0,-1000*sinf(R),1000*cosf(R)}; G.aim_set=false; sm_tilt(&G,a); sm_tick(&G,T+=40); sm_tilt(&G,c); sm_tick(&G,T+=40);
   printf("tip the top down 5 degrees: dot %.1f right, %.1f down\n",G.aim_x,G.aim_y); need(G.aim_y<-4.5f&&G.aim_y>-5.5f&&fabsf(G.aim_x)<.3f,1,1,"tip the top down, dot rolls up");
   /* held up in front of you, like reading a phone: still works */
   float u[3]={0,1000,0}; G.aim_set=false; sm_tilt(&G,u); sm_tick(&G,T+=40); float v[3]={-1000*sinf(R),1000*cosf(R),0}; sm_tilt(&G,v); sm_tick(&G,T+=40);
   printf("held upright, tip right 5 degrees: dot %.1f right, %.1f down\n",G.aim_x,G.aim_y); need(G.aim_x>4.5f&&G.aim_x<5.5f,1,1,"held upright, tip right"); }
 static const char*R[5]={"common","uncommon","rare","epic","legend"};
 printf("\nwhole catches, tapping about 3 a second: got past step 1 / caught / steady score out of 10\n  %-24s","");for(int r=0;r<5;r++)printf("%-19s",R[r]);puts("");
 static int sc[HANDS][5],ct[HANDS][5]; static float st[HANDS][5];
 for(int h=0;h<HANDS;h++){ printf("  %-24s",H[h].n); for(int r=0;r<5;r++){ sc[h][r]=play(h,h,r,3.0f,&st[h][r],&ct[h][r]); char b[32]; snprintf(b,32,"%3d%% %3d%% %4.1f",sc[h][r],ct[h][r],st[h][r]); printf("%-19s",b);} puts(""); }
 printf("\ntapping speed with a normal hand: caught\n"); static const float pps[4]={1.5f,2.f,2.5f,4.f}; int byp[4][5];
 for(int k=0;k<4;k++){ printf("  %.1f a second            ",pps[k]); for(int r=0;r<5;r++){ float x; int y; play(NORMAL,NORMAL,r,pps[k],&x,&y); byp[k][r]=y; printf("%-19d",y);} puts(""); }
 for(int r=0;r<5;r++){ need(sc[STILL][r],97,100,"very steady"); need(ct[STILL][r],95,100,"very steady caught"); need(sc[NORMAL][r],r<4?95:85,100,"normal hand");
   need(sc[WALK][r],r<3?90:70,100,"walking along"); need(sc[SWING][r],0,10,"swinging it about doesn't work"); if(r<3) need((int)(st[TABLE][r]*10),40,50,"a table earns half"); need(ct[TABLE][r],r<3?95:40,100,"lying on a table works for common ones");
   need((int)(st[STILL][r]*10),r<2?90:70,100,"a very steady hand earns nearly it all"); need(byp[3][r],95,100,"4 taps a second catches anything"); }
 need(sc[SHAKY][0],95,100,"shaky common"); need(sc[SHAKY][4],50,100,"shaky legend"); need(sc[NOISY][0],95,100,"noisy chip"); need(sc[NOISY][4],70,100,"noisy chip legend");
 need(sc[BRISK][0],85,100,"brisk walk common"); need(sc[BLIND][0],95,100,"a common doesn't wriggle"); need(sc[BLIND][4],0,sc[NORMAL][4]-15,"a legend needs watching");
 need(byp[0][0],80,100,"1.5 taps a second catches a common"); need(byp[1][1],85,100,"2 taps a second catches an uncommon"); need(byp[2][4],50,100,"2.5 taps a second, a legend at least half the time");
 need((int)(st[WALK][0]*10),0,95,"walking isn't a free 10");
 /* a wrong resting reading puts itself right */
 for(int d=5;d<=40;d+=5){ sm_init(&G,0,1,T); reset(); for(int i=0;i<60;i++){ float a[3]={0,0,1000},w[3]={OFF[0],OFF[1],OFF[2]+d}; T+=40; sm_motion(&G,sm_steady(&S,a,w)); } int mv=0; for(int i=0;i<500;i++){ step(&H[STILL]); mv+=G.shake>hand_of(&G)*2.1f;} need(100*mv/500,0,14,"opened while turning"); }
 S.last=35; float m=0; for(int i=0;i<10;i++) m=sm_steady_missed(&S); if(m<30)fails++; for(int i=0;i<20;i++) m=sm_steady_missed(&S); if(m!=0||S.missed<SM_STEADY_LOST)fails++;
 printf(fails?"%d FAILED\n":"ALL OK\n",fails); return fails!=0; }
