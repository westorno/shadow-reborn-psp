/*
 * Shadow Reborn - PSP homebrew prototype 0.3
 * Original game inspired by side-view shadow-fighting games.
 * No Shadow Fight 2 copyrighted assets are included.
 */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <string.h>
#include <math.h>

PSP_MODULE_INFO("Shadow Reborn", 0, 3, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define SW 480
#define SH 272
#define BW 512
#define PI 3.14159265f

static unsigned int __attribute__((aligned(16))) list[262144];

typedef struct { unsigned int color; float x,y,z; } Vertex;
typedef struct {
    float x, vy;
    int hp, facing, attack, attackTick, hitstun, flash, block;
    int jump, crouch, walk;
} Fighter;

static Fighter player, foe;
static int state=0; /* 0 title, 1 map, 2 equipment, 3 fight, 4 result */
static int stage=0, weapon=0, armor=0, wins=0, result=0;
static int frame=0, prev=0, pause=0;
static const char *stageNames[]={"THE DOJO","BAMBOO FOREST","OLD TEMPLE","SHOGUN GATE"};
static const char *weaponNames[]={"TRAINING SWORD","KATANA","TWIN BLADES"};
static const char *armorNames[]={"TRAVEL CLOTH","LIGHT ARMOR","DARK ARMOR"};

static unsigned int rgba(int r,int g,int b,int a) {
    return ((unsigned int)a<<24)|((unsigned int)b<<16)|((unsigned int)g<<8)|(unsigned int)r;
}
static void poly(Vertex *v,int n) {
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D,n,0,v);
}
static void rect(float x,float y,float w,float h,unsigned int c) {
    Vertex v[4]={{c,x,y,0},{c,x+w,y,0},{c,x+w,y+h,0},{c,x,y+h,0}};
    poly(v,4);
}
static void circle(float x,float y,float r,unsigned int c) {
    Vertex v[22]; int i;
    v[0]=(Vertex){c,x,y,0};
    for(i=0;i<=20;i++){float a=2.0f*PI*i/20.0f;v[i+1]=(Vertex){c,x+cosf(a)*r,y+sinf(a)*r,0};}
    poly(v,22);
}
static void thickline(float x1,float y1,float x2,float y2,float w,unsigned int c) {
    float dx=x2-x1,dy=y2-y1,len=sqrtf(dx*dx+dy*dy),nx,ny;
    Vertex v[4];
    if(len<0.01f)return;
    nx=-dy*w/(2*len); ny=dx*w/(2*len);
    v[0]=(Vertex){c,x1+nx,y1+ny,0}; v[1]=(Vertex){c,x2+nx,y2+ny,0};
    v[2]=(Vertex){c,x2-nx,y2-ny,0}; v[3]=(Vertex){c,x1-nx,y1-ny,0};
    poly(v,4);
}
static float clampf(float x,float a,float b){return x<a?a:(x>b?b:x);}

static void background(int night) {
    int i;
    rect(0,0,SW,SH,night?0xff332b40:0xffb8a5a0);
    rect(0,0,SW,164,night?0xff51445b:0xffc7aaa0);
    /* layered mountains / rooftops */
    for(i=0;i<7;i++){
        float x=i*82.0f-25.0f;
        rect(x,112+(i%3)*9,58,68,night?0xff62576a:0xff8b7478);
        rect(x+8,96+(i%3)*9,42,20,night?0xff443c52:0xff66565f);
        rect(x+25,79+(i%3)*9,8,19,night?0xff443c52:0xff66565f);
    }
    rect(0,180,SW,42,night?0xff8a777d:0xffc7a184);
    rect(0,222,SW,50,0xff39333d);
    rect(0,219,SW,4,0xffe3c7a1);
    for(i=0;i<7;i++) rect(18+i*72,246,34,2,0xff665760);
}
static void title_screen(void) {
    background(1);
    rect(38,42,404,180,0xee171521);
    rect(54,57,372,3,0xffd6ae70);
    rect(54,187,372,2,0xff80634d);
    /* emblem */
    circle(240,103,30,0xffc69b61); circle(240,103,24,0xff24202d);
    thickline(225,116,251,84,5,0xffd8b477);
    thickline(251,84,254,119,5,0xffd8b477);
    pspDebugScreenSetXY(13,8); pspDebugScreenSetTextColor(0xffffffff);
    pspDebugScreenPrintf("SHADOW REBORN");
    pspDebugScreenSetXY(15,11); pspDebugScreenPrintf("A PSP FIGHTING ADVENTURE");
    pspDebugScreenSetXY(13,17); pspDebugScreenPrintf("PRESS START");
    pspDebugScreenSetXY(11,20); pspDebugScreenPrintf("v0.3  |  ORIGINAL HOMEBREW");
}
static void draw_map(void) {
    int i;
    background(1);
    rect(22,20,436,230,0xee211c29);
    pspDebugScreenSetXY(2,2); pspDebugScreenSetTextColor(0xffffffff);
    pspDebugScreenPrintf("WORLD MAP");
    /* path */
    thickline(75,155,395,105,5,0xffc49b65);
    for(i=0;i<4;i++){
        float x=75+i*106.0f, y=155-i*16.5f;
        circle(x,y,18,stage==i?0xffffd36f:0xff7b6872);
        circle(x,y,11,0xff28232f);
        if(i<=wins || i==0) circle(x,y,5,0xffe8c58d);
        pspDebugScreenSetXY(4+i*13,19-(i%2)); pspDebugScreenPrintf("%d",i+1);
    }
    rect(34,194,412,35,0xff403442);
    pspDebugScreenSetXY(5,25); pspDebugScreenPrintf("LEFT/RIGHT: SELECT   X: ENTER   TRIANGLE: BACK");
    pspDebugScreenSetXY(15,22); pspDebugScreenPrintf("SELECTED: %s",stageNames[stage]);
}
static void draw_equipment(void) {
    background(1);
    rect(24,18,432,236,0xee211c29);
    pspDebugScreenSetXY(2,2); pspDebugScreenSetTextColor(0xffffffff);
    pspDebugScreenPrintf("EQUIPMENT");
    /* fighter preview */
    circle(240,91,15,0xff17131d);
    rect(226,108,28,48,0xff17131d);
    thickline(230,119,205,151,9,0xff17131d);
    thickline(250,119,274,149,9,0xff17131d);
    thickline(231,154,220,190,10,0xff17131d);
    thickline(249,154,261,190,10,0xff17131d);
    rect(224,145,32,5,armor==0?0xffbd8149:(armor==1?0xff537c9a:0xff554d76));
    if(weapon==1) thickline(275,146,302,104,4,0xffd9d1c2);
    else if(weapon==2){thickline(275,146,295,112,3,0xffd9d1c2);thickline(205,151,187,118,3,0xffd9d1c2);}
    else thickline(275,146,292,128,3,0xffc49b65);
    rect(44,198,392,37,0xff443746);
    pspDebugScreenSetXY(4,20); pspDebugScreenPrintf("SQUARE / CIRCLE: CHANGE WEAPON");
    pspDebugScreenSetXY(4,22); pspDebugScreenPrintf("L / R: CHANGE ARMOR");
    pspDebugScreenSetXY(4,24); pspDebugScreenPrintf("X: START FIGHT    TRIANGLE: MAP");
    pspDebugScreenSetXY(4,16); pspDebugScreenPrintf("WEAPON: %s",weaponNames[weapon]);
    pspDebugScreenSetXY(4,18); pspDebugScreenPrintf("ARMOR:  %s",armorNames[armor]);
}
static void resetfighter(Fighter *f,float x,int face){
    memset(f,0,sizeof(*f)); f->x=x;f->hp=100;f->facing=face;
}
static void startfight(void){
    resetfighter(&player,135,1);resetfighter(&foe,345,-1);
    state=3;frame=0;prev=0;pause=0;
}
static void fighter_draw(Fighter *f,int hero) {
    unsigned int c=f->flash?0xffb9b9ff:(hero?0xff121019:0xff211924);
    float d=(float)f->facing, y=190+f->vy, bob=(!f->jump&&!f->attack)?sinf((float)f->walk*.25f)*2:0;
    float tx=y-70+(f->crouch?12:0)+bob;
    float shoulder=f->x, hip=f->x;
    float handx=shoulder+d*22,handy=tx+25;
    float foot1=hip+d*14,foot2=hip-d*13;
    if(f->jump){foot1-=7;foot2-=12;}
    if(f->attack==1){handx=shoulder+d*(f->attackTick>5?39:25);handy=tx+13;}
    if(f->attack==2){handx=shoulder+d*30;handy=tx+31;foot1=hip+d*39;}
    /* shadow */
    rect(f->x-24,216,48,4,0x55303030);
    thickline(hip-5,tx+38,foot2,y,9,c);
    thickline(hip+5,tx+38,foot1,y,9,c);
    rect(hip-12,tx,24,40,c);
    circle(hip,tx-13,11,c);
    thickline(shoulder-d*7,tx+8,shoulder-d*20,tx+29,7,c);
    thickline(shoulder+d*7,tx+8,handx,handy,8,c);
    rect(hip-12,tx+24,24,5,hero?0xffb77b42:0xff5269a5);
    if(weapon>0 && hero) thickline(handx,handy,handx+d*(weapon==2?28:38),handy-30,3,0xffd9d4c8);
    if(f->block) thickline(shoulder+d*13,tx-1,shoulder+d*22,tx+14,5,0xffc9b38d);
}
static void healthbar(void) {
    int a=player.hp*2,b=foe.hp*2;
    rect(22,14,205,17,0xff211b25);rect(253,14,205,17,0xff211b25);
    rect(24,16,a,13,0xff58b85b);rect(256+200-b,16,b,13,0xff58b85b);
    rect(232,11,16,23,0xffd4b27b);
}
static void hit(Fighter *t,int damage,float push){
    if(t->block){damage/=4;push*=.2f;}else{t->hitstun=10;t->flash=7;}
    t->hp-=damage;if(t->hp<0)t->hp=0;t->x+=push;
}
static void attack(Fighter *a,Fighter *t,int kind){
    if(a->attack || a->hitstun || a->jump)return;
    a->attack=kind;a->attackTick=kind==1?16:21;
}
static void updatefight(unsigned int b,unsigned int pressed){
    float dx=foe.x-player.x,dist=fabsf(dx);
    player.facing=dx>=0?1:-1;foe.facing=-player.facing;
    player.block=(b&PSP_CTRL_CIRCLE)!=0;
    player.crouch=(b&PSP_CTRL_DOWN)!=0;
    if(!player.hitstun){
        if(b&PSP_CTRL_LEFT){player.x-=player.crouch?1.1f:2.2f;player.walk++;}
        if(b&PSP_CTRL_RIGHT){player.x+=player.crouch?1.1f:2.2f;player.walk++;}
        if((pressed&PSP_CTRL_UP)&&!player.jump&&!player.crouch)player.jump=1,player.vy=-9.5f;
        if(pressed&PSP_CTRL_SQUARE)attack(&player,&foe,1);
        if(pressed&PSP_CTRL_CROSS)attack(&player,&foe,2);
    }
    if(!foe.hitstun&&!foe.attack){
        if(dist>62){foe.x+=player.x>foe.x?1.0f:-1.0f;foe.walk++;}
        else if(frame%42==0)attack(&foe,&player,(frame%3)?1:2);
        foe.block=(frame%97>84 && dist<60);
    }
    Fighter *aa[2]={&player,&foe},*tt[2]={&foe,&player};
    int i;
    for(i=0;i<2;i++){
        Fighter *a=aa[i],*t=tt[i];
        if(a->attack){
            a->attackTick--;
            if(a->attackTick==9 && fabsf(t->x-a->x)<66 && !a->flash)
                hit(t,a->attack==1?9:13,a->facing*(a->attack==1?8:12)),a->flash=1;
            if(a->attackTick<=0)a->attack=0,a->flash=0;
        }
        if(a->hitstun>0)a->hitstun--;
        if(a->flash>0)a->flash--;
        if(a->jump){a->vy+=.58f;if(190+a->vy>=190){a->vy=0;a->jump=0;}}
        a->x=clampf(a->x,28,452);
    }
    if(player.hp<=0||foe.hp<=0){result=foe.hp<=0;state=4;if(result)wins++;}
}
static void fight_screen(void){
    background(stage==2||stage==3);
    fighter_draw(&player,1);fighter_draw(&foe,0);healthbar();
    pspDebugScreenSetXY(1,1);pspDebugScreenSetTextColor(0xffffffff);
    pspDebugScreenPrintf("%s   WINS %d",stageNames[stage],wins);
    if(pause){rect(150,88,180,92,0xee171521);pspDebugScreenSetXY(18,13);pspDebugScreenPrintf("PAUSED");pspDebugScreenSetXY(13,16);pspDebugScreenPrintf("START: RESUME");}
}
static void result_screen(void){
    background(1);rect(70,55,340,145,0xee171521);
    pspDebugScreenSetXY(15,10);pspDebugScreenSetTextColor(0xffffffff);
    pspDebugScreenPrintf(result?"VICTORY!":"DEFEAT");
    pspDebugScreenSetXY(10,15);pspDebugScreenPrintf("X: WORLD MAP   SQUARE: REMATCH");
    pspDebugScreenSetXY(13,18);pspDebugScreenPrintf("WINS: %d",wins);
}

int main(void){
    SceCtrlData pad;unsigned int b,pressed;
    sceCtrlSetSamplingCycle(0);sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    sceGuInit();
    sceGuStart(GU_DIRECT,list);
    sceGuDrawBuffer(GU_PSM_8888,(void*)0x00000,BW);
    sceGuDispBuffer(SW,SH,(void*)0x88000,BW);
    sceGuDepthBuffer((void*)0x110000,BW);
    sceGuOffset(2048-(SW/2),2048-(SH/2));
    sceGuViewport(2048,2048,SW,SH);
    sceGuScissor(0,0,SW,SH);sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);sceGuDisable(GU_CULL_FACE);
    sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuDisplay(GU_TRUE);
    pspDebugScreenInit();

    while(1){
        sceCtrlReadBufferPositive(&pad,1);b=pad.Buttons;pressed=b&~prev;
        if(state==0){if(pressed&PSP_CTRL_START)state=1;}
        else if(state==1){
            if(pressed&PSP_CTRL_LEFT)stage=(stage+3)%4;
            if(pressed&PSP_CTRL_RIGHT)stage=(stage+1)%4;
            if(pressed&PSP_CTRL_CROSS)state=2;
            if(pressed&PSP_CTRL_TRIANGLE)state=0;
        }else if(state==2){
            if(pressed&PSP_CTRL_SQUARE)weapon=(weapon+1)%3;
            if(pressed&PSP_CTRL_CIRCLE)weapon=(weapon+2)%3;
            if(pressed&PSP_CTRL_LTRIGGER)armor=(armor+2)%3;
            if(pressed&PSP_CTRL_RTRIGGER)armor=(armor+1)%3;
            if(pressed&PSP_CTRL_CROSS)startfight();
            if(pressed&PSP_CTRL_TRIANGLE)state=1;
        }else if(state==3){
            if(pressed&PSP_CTRL_START)pause=!pause;
            if(!pause)updatefight(b,pressed);
        }else if(state==4){
            if(pressed&PSP_CTRL_CROSS)state=1;
            if(pressed&PSP_CTRL_SQUARE)startfight();
        }
        prev=b;
        sceGuStart(GU_DIRECT,list);
        sceGuClearColor(0xff332b40);sceGuClear(GU_COLOR_BUFFER_BIT);
        pspDebugScreenClear();
        if(state==0)title_screen();
        else if(state==1)draw_map();
        else if(state==2)draw_equipment();
        else if(state==3)fight_screen();
        else result_screen();
        sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuSwapBuffers();
        frame++;
    }
    sceGuTerm();sceKernelExitGame();return 0;
}
