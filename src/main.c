/*
 * Shadow Reborn - PSP homebrew prototype 0.2
 * Original procedural placeholder art; no Shadow Fight 2 assets included.
 * Target: PSP / PSPSDK
 */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <string.h>
#include <math.h>

PSP_MODULE_INFO("Shadow Reborn", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define SCREEN_W 480
#define SCREEN_H 272
#define BUF_WIDTH 512
#define PI 3.14159265358979323846f

static unsigned int __attribute__((aligned(16))) list[262144];
static unsigned int __attribute__((aligned(16))) fb0[BUF_WIDTH * SCREEN_H];
static unsigned int __attribute__((aligned(16))) fb1[BUF_WIDTH * SCREEN_H];

typedef struct { float x, y, z; unsigned int color; } Vertex;

typedef struct {
    float x, ground, vy;
    int hp, facing;
    int attack_timer, attack_kind, attack_hit;
    int hit_stun, hit_flash, blocking;
    int crouching, jumping;
    int walk_phase;
    int combo_step, combo_window;
    int ai_wait;
} Fighter;

static Fighter hero, enemy;
static int game_state = 0; /* 0 title, 1 fight, 2 result */
static int result_won = 0;
static int frame_count = 0;
static unsigned int previous_buttons = 0;

static void draw_poly(Vertex *v, int count) {
    sceGuDrawArray(GU_TRIANGLE_FAN,
        GU_VERTEX_32BITF | GU_COLOR_8888 | GU_TRANSFORM_2D, count, 0, v);
}
static void rect(float x,float y,float w,float h,unsigned int c) {
    Vertex v[4]={{x,y,0,c},{x+w,y,0,c},{x+w,y+h,0,c},{x,y+h,0,c}};
    draw_poly(v,4);
}
static void circle(float x,float y,float r,unsigned int c) {
    Vertex v[22]; int i;
    v[0].x=x; v[0].y=y; v[0].z=0; v[0].color=c;
    for(i=0;i<=20;i++) {
        float a=2.0f*PI*(float)i/20.0f;
        v[i+1].x=x+cosf(a)*r; v[i+1].y=y+sinf(a)*r;
        v[i+1].z=0; v[i+1].color=c;
    }
    draw_poly(v,22);
}
static void line(float x1,float y1,float x2,float y2,float width,unsigned int c) {
    float dx=x2-x1,dy=y2-y1,len=sqrtf(dx*dx+dy*dy),nx,ny;
    Vertex v[4];
    if(len<0.01f) return;
    nx=-dy*width/(2.0f*len); ny=dx*width/(2.0f*len);
    v[0]=(Vertex){x1+nx,y1+ny,0,c}; v[1]=(Vertex){x2+nx,y2+ny,0,c};
    v[2]=(Vertex){x2-nx,y2-ny,0,c}; v[3]=(Vertex){x1-nx,y1-ny,0,c};
    draw_poly(v,4);
}
static float clampf(float v,float lo,float hi) { return v<lo?lo:(v>hi?hi:v); }

static void draw_background(void) {
    int i;
    rect(0,0,480,272,0xffd7b7a2);
    rect(0,0,480,154,0xffb99a91);
    /* Distant rooftops and temple silhouettes - original placeholder scene. */
    for(i=0;i<8;i++) {
        float x=(float)(i*72-18);
        rect(x,108+(i%3)*10,49,66,0xff8d7779);
        rect(x+7,94+(i%3)*10,35,17,0xff75636a);
        rect(x+21,80+(i%3)*10,7,16,0xff75636a);
    }
    rect(0,174,480,48,0xffc49b7e);
    rect(0,220,480,52,0xff574b4c);
    rect(0,218,480,3,0xffead0ad);
    for(i=0;i<6;i++) rect(35+i*78,242,34,2,0xff786364);
}
static void draw_fighter(Fighter *f,int player) {
    unsigned int c=f->hit_flash?0xffb9b9ff:(player?0xff17131d:0xff211b27);
    float dir=(float)f->facing;
    float bob=(!f->jumping && !f->crouching && f->attack_timer==0)?
        sinf((float)f->walk_phase*0.22f)*1.4f:0.0f;
    float base=f->ground+f->vy;
    float torso_y=base-72.0f+bob+(f->crouching?13.0f:0.0f);
    float shoulder=f->x, hip=f->x;
    float front_hand_x=shoulder+dir*22.0f, front_hand_y=torso_y+25.0f;
    float back_hand_x=shoulder-dir*20.0f, back_hand_y=torso_y+28.0f;
    float front_foot_x=hip+dir*13.0f, back_foot_x=hip-dir*12.0f;
    float front_foot_y=base, back_foot_y=base;

    rect(f->x-24,222,48,4,0x55303030);
    if(f->jumping) { front_foot_y-=5; back_foot_y-=11; }
    if(f->crouching) { front_foot_x=hip+dir*19; back_foot_x=hip-dir*12; }
    if(f->attack_timer>0 && f->attack_kind==2 && f->attack_timer>=7) {
        front_foot_x=hip+dir*43; front_foot_y=base-25;
    }
    line(hip-5,torso_y+37,back_foot_x,back_foot_y,8,c);
    line(hip+5,torso_y+37,front_foot_x,front_foot_y,8,c);
    rect(hip-12,torso_y,24,39,c);
    circle(hip,torso_y-12,11,c);
    if(f->blocking) {
        front_hand_x=shoulder+dir*14; front_hand_y=torso_y+1;
        back_hand_x=shoulder-dir*5; back_hand_y=torso_y+7;
    }
    if(f->attack_timer>0 && f->attack_kind==1) {
        float extend=(f->attack_timer>8)?37.0f:25.0f;
        front_hand_x=shoulder+dir*extend; front_hand_y=torso_y+12;
    } else if(f->attack_timer>0 && f->attack_kind==2) {
        front_hand_x=shoulder+dir*30; front_hand_y=torso_y+31;
    }
    line(shoulder-dir*7,torso_y+8,back_hand_x,back_hand_y,7,c);
    line(shoulder+dir*7,torso_y+8,front_hand_x,front_hand_y,8,c);
    rect(hip-12,torso_y+23,24,4,player?0xff4e91d8:0xff9b493c);
    if(f->blocking) line(shoulder+dir*13,torso_y-1,shoulder+dir*20,torso_y+12,4,0xffb9a47f);
}
static void draw_health(void) {
    int a=hero.hp*2,b=enemy.hp*2;
    rect(24,17,204,16,0xff30252b); rect(252,17,204,16,0xff30252b);
    rect(26,19,a,12,0xff55b85b); rect(254+(200-b),19,b,12,0xff55b85b);
    rect(230,14,20,22,0xffe2c69c);
    rect(24,37,hero.combo_step?42:8,3,0xffd5b56d);
}
static void reset_fighter(Fighter *f,float x,int facing) {
    memset(f,0,sizeof(*f));
    f->x=x; f->ground=218; f->hp=100; f->facing=facing; f->ai_wait=25;
}
static void start_fight(void) {
    reset_fighter(&hero,135,1); reset_fighter(&enemy,345,-1);
    game_state=1; frame_count=0; previous_buttons=0;
}
static void take_hit(Fighter *target,int damage,float push) {
    if(target->blocking && !target->jumping) {
        damage=(damage+3)/4;
        push*=0.25f;
    } else {
        target->hit_stun=9;
        target->hit_flash=7;
    }
    target->hp-=damage;
    if(target->hp<0) target->hp=0;
    target->x+=push;
}
static void begin_attack(Fighter *a,int kind) {
    if(a->attack_timer>0 || a->hit_stun>0 || a->jumping) return;
    a->attack_kind=kind;
    a->attack_timer=(kind==1)?18:25;
    a->attack_hit=0;
    a->blocking=0;
}
static void update_attack(Fighter *a,Fighter *target) {
    int active;
    float distance;
    if(a->attack_timer<=0) return;
    a->attack_timer--;
    active=(a->attack_kind==1)?
        (a->attack_timer>=7 && a->attack_timer<=13):
        (a->attack_timer>=9 && a->attack_timer<=17);
    if(active && !a->attack_hit) {
        distance=fabsf(target->x-a->x);
        if(distance<((a->attack_kind==1)?64.0f:70.0f) &&
           fabsf(target->ground+target->vy-a->ground-a->vy)<48.0f) {
            int damage=(a->attack_kind==1)?9:13;
            take_hit(target,damage,(float)a->facing*((a->attack_kind==1)?8.0f:12.0f));
            a->attack_hit=1;
        }
    }
}
static void update_fighter_status(Fighter *f) {
    if(f->hit_stun>0) f->hit_stun--;
    if(f->hit_flash>0) f->hit_flash--;
    if(f->combo_window>0) f->combo_window--;
    else f->combo_step=0;
    if(f->jumping) {
        f->vy+=0.62f;
        if(f->ground+f->vy>=218.0f) { f->vy=0; f->jumping=0; }
    }
    f->x=clampf(f->x,30,450);
}
static void update_fight(SceCtrlData *pad) {
    unsigned int b=pad->Buttons,pressed=b&~previous_buttons;
    float dx=enemy.x-hero.x,dist=fabsf(dx);
    hero.facing=(dx>=0)?1:-1; enemy.facing=-hero.facing;

    hero.blocking=(b&PSP_CTRL_CIRCLE)?1:0;
    hero.crouching=(b&PSP_CTRL_DOWN)?1:0;
    if(hero.hit_stun==0) {
        if(b&PSP_CTRL_LEFT) { hero.x-=hero.crouching?1.15f:2.25f; hero.walk_phase++; }
        if(b&PSP_CTRL_RIGHT) { hero.x+=hero.crouching?1.15f:2.25f; hero.walk_phase++; }
        if((pressed&PSP_CTRL_UP) && !hero.jumping && !hero.crouching) {
            hero.jumping=1; hero.vy=-10.0f; hero.blocking=0;
        }
        if(pressed&PSP_CTRL_SQUARE) {
            if(hero.combo_window>0 && hero.combo_step<2) hero.combo_step++;
            else hero.combo_step=1;
            hero.combo_window=24;
            begin_attack(&hero,1);
        }
        if(pressed&PSP_CTRL_CROSS) { hero.combo_step=0; begin_attack(&hero,2); }
    }

    /* Opponent: closes distance, guards occasionally and chooses punches/kicks. */
    enemy.blocking=0;
    if(enemy.hit_stun==0 && enemy.attack_timer==0) {
        if(dist>65.0f) {
            enemy.x+=(hero.x>enemy.x?1.05f:-1.05f);
            enemy.walk_phase++;
        } else {
            enemy.ai_wait--;
            if(enemy.ai_wait<=0) {
                if((frame_count%5)==0 && dist<52.0f) enemy.blocking=1;
                else begin_attack(&enemy,(frame_count%3==0)?2:1);
                enemy.ai_wait=34+(frame_count%24);
            }
        }
    }
    if(hero.attack_timer>0) update_attack(&hero,&enemy);
    if(enemy.attack_timer>0) update_attack(&enemy,&hero);
    update_fighter_status(&hero); update_fighter_status(&enemy);

    if(hero.hp<=0 || enemy.hp<=0) {
        result_won=(enemy.hp<=0); game_state=2;
    }
    previous_buttons=b;
}
static void draw_title(void) {
    rect(49,58,382,151,0xdd211b25);
    rect(75,82,330,3,0xffc59d68);
}
int main(void) {
    SceCtrlData pad;
    sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    sceGuInit();
    sceGuStart(GU_DIRECT,list);
    sceGuDrawBuffer(GU_PSM_8888,(void*)0,BUF_WIDTH);
    sceGuDispBuffer(SCREEN_W,SCREEN_H,fb0,BUF_WIDTH);
    sceGuDepthBuffer((void*)(BUF_WIDTH*SCREEN_H*4),BUF_WIDTH);
    sceGuOffset(2048-(SCREEN_W/2),2048-(SCREEN_H/2));
    sceGuViewport(2048,2048,SCREEN_W,SCREEN_H);
    sceGuDepthRange(0xc350,0x2710);
    sceGuScissor(0,0,SCREEN_W,SCREEN_H);
    sceGuEnable(GU_SCISSOR_TEST); sceGuDisable(GU_DEPTH_TEST);
    sceGuShadeModel(GU_SMOOTH); sceGuDisable(GU_CULL_FACE);
    sceGuFinish(); sceGuSync(0,0); sceDisplayWaitVblankStart(); sceGuDisplay(GU_TRUE);
    pspDebugScreenInit();

    while(1) {
        sceCtrlReadBufferPositive(&pad,1);
        if(game_state==0) {
            if(pad.Buttons&PSP_CTRL_START) start_fight();
        } else if(game_state==1) update_fight(&pad);
        else if(game_state==2) {
            if(pad.Buttons&PSP_CTRL_START) { game_state=0; previous_buttons=pad.Buttons; }
        }

        sceGuStart(GU_DIRECT,list);
        sceGuClearColor(0xffd7b7a2); sceGuClear(GU_COLOR_BUFFER_BIT);
        draw_background();
        if(game_state==0) draw_title();
        else {
            draw_fighter(&hero,1); draw_fighter(&enemy,0); draw_health();
        }
        sceGuFinish(); sceGuSync(0,0); sceDisplayWaitVblankStart(); sceGuSwapBuffers();

        pspDebugScreenSetXY(1,1);
        pspDebugScreenSetTextColor(0xffffffff);
        if(game_state==0) {
            pspDebugScreenPrintf("SHADOW REBORN 0.2\n\n  FIGHTING SYSTEM TEST\n\n  PRESS START\n\n\n  UP: JUMP   DOWN: CROUCH\n  SQUARE: PUNCH   CROSS: KICK\n  CIRCLE: BLOCK\n");
        } else if(game_state==1) {
            pspDebugScreenPrintf("SHADOW REBORN     YOU %d     FOE %d\n",hero.hp,enemy.hp);
            pspDebugScreenPrintf("LEFT/RIGHT MOVE  UP JUMP  DOWN CROUCH\nSQUARE PUNCH  CROSS KICK  CIRCLE BLOCK\n");
        } else {
            pspDebugScreenPrintf(result_won?"VICTORY!\n\nPRESS START FOR MENU\n":"DEFEAT\n\nPRESS START FOR MENU\n");
        }
        frame_count++;
    }
    sceGuTerm(); sceKernelExitGame(); return 0;
}
