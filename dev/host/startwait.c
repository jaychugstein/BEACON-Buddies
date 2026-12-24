// A buddy must not be waiting the moment you start: the first wait runs from reaching the radar (0.9.8).
#include <stdio.h>
#include <string.h>
#include "../src/sigmon_core.c"
static sm_game_t G; static unsigned T=1000;
static void feed(void){for(int i=0;i<12;i++){sm_sighting_t s={0x7000u+(unsigned)i*104729u,(uint8_t)(i%30),(uint8_t)(i%3),6,(int8_t)-50};sm_sight(&G,&s);}}
int main(void){
  int worst=999999, firstmin=999999;
  for(int seed=1;seed<=200;seed++){
    sm_init(&G,0,(unsigned)seed*7919u,T); G.save.lights=LT_HIGH; G.save.seen_help=1; G.screen=SC_TITLE;
    for(int i=0;i<1200;i++){T+=50;feed();sm_tick(&G,T);G.tone_count=0;}   /* a minute on the title */
    go(&G,SC_RADAR); unsigned st=T; int got=-1;
    for(int i=0;i<1600 && got<0;i++){T+=50;feed();sm_tick(&G,T);G.tone_count=0;if(target_ok(&G))got=(int)(T-st);}
    if(got>=0 && got<firstmin) firstmin=got;
  }
  printf("after a minute on the title, the soonest a buddy turned up on the radar: %.1f s (should be 10 s or more)\n", firstmin/1000.0);
  return firstmin<9500;
}
