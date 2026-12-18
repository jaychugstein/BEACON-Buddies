import sys
from PIL import Image
FG=(226,240,255); BG=(2,4,10); GAP=(30,30,34)
def load(n):
    rows=open('shots/%s.pbm'%n).read().split()[3:]
    im=Image.new('RGB',(128,64),BG)
    for y,r in enumerate(rows):
        for x,c in enumerate(r):
            if c=='1': im.putpixel((x,y),FG)
    return im.resize((512,256),Image.NEAREST)
out=sys.argv[1]
M={'title':'01_title','how-to-play':'02_help1','listening':'03_radar_listening','something':'04_radar_something',
'catch-it':'06_radar_catch_it','stay-still':'07_sense','analyze':'08b_analyze_rarity','scared-away':'14_fled','mash':'09_mash','caught':'10_caught','naming':'11_name',
'spot-quiet':'12_radar_quiet','another':'15_caught_another','compare':'16b_compare_new','are-you-sure':'16c_sure','grown':'17b_grown_mega','menu':'18_menu','my-buddies':'20_index_next','learn-scores':'21_learn_stats','learn-story':'21b_learn_story','learn-what':'22_learn_what','learn-how':'23_learn_how','hurry':'05c_radar_restless','radar-warmer':'05f_radar_warmer','radar-colder':'05h_radar_colder','grown-big':'17_grown_big','radios':'02_help11','hold-still':'02_try_1','congratulations':'30_ending_words','milestone':'32_milestone'}
for k,v in M.items(): load(v).save('%s/%s.png'%(out,k))
grid=['title','catch-it','stay-still','analyze','mash','caught','compare','my-buddies','grown']
G=Image.new('RGB',(1600,816),GAP)
for i,k in enumerate(grid):
    G.paste(Image.open('%s/%s.png'%(out,k)),(16+(i%3)*528,16+(i//3)*264))
G.save('%s/screens.png'%out)
