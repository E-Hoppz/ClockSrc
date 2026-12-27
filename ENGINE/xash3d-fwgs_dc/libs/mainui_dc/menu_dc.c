/* ClockSrc mainui_dc - FrogHouse Records 2026
   Native Dreamcast menu implementing Xash3D MENUAPI statically.
   HALF-LIFE splash (no buttons), real HL background tiles, WON pixel layout: white title, gold underlined menu (OG yellow->gold), gray descriptions, version bottom right, hover bright/white underline, pressed dark offset; gold plate dialogs only -> click/key reveals WON-style buttons.
   Gold text only for title/menu items (CS orange -> gold), white dialog text,
   shiny gold plate dialogs drawn with dithered FillRGBA bands.
   Version string bottom: ClockSrc v0.21 (XASH_VERSION in com_strings.h).
   No TimePiece, no website text. Credits loud. */
#include <string.h>
#include "xash3d_types.h"
#include "menu_int.h"
#include "keydefs.h"

static ui_enginefuncs_t *eng;
static ui_globalvars_t *globals;
static int active = 0;
static int revealed = 0; /* splash state */
static int cursor = 0;
static int pressed = 0; /* click/enter held: pressed state */
static int mouse_x = 320, mouse_y = 240;
static HIMAGE bg_tiles[12];
static int bg_loaded = 0;
static unsigned frame_no = 0; /* sparkle glint clock */

typedef struct { const char *label; const char *cmd; const char *hint; } item_t;
static const item_t items[] = {
 { "New game",      "map c0a0",        "Start a new game" },
 { "Hazard course", "map t0a0",        "Learn how to play Half-Life" },
 { "Configuration", "menu_options",    "Configure Half-Life" },
 { "Load game",     "menu_load",       "Load a previously saved game" },
 { "Multiplayer",   "menu_multiplayer","Play Half-Life with other people" },
 { "Play a custom game",   "menu_custom",     "Play a custom game" },
 { "View Readme.txt","menu_readme",    "View the readme file" },
 { "Preview other Sierra games",      "menu_previews",   "Preview other Sierra games" },
 { "Quit playing Half-Life",          "quit",            "Quit playing Half-Life" },
};
#define NITEMS 9

static void load_bg(void){
  if(bg_loaded) return; bg_loaded=1;
  const char *rows="123"; const char *cols="abcd";
  int i=0;
  for(int r=0;r<3;r++) for(int c=0;c<4;c++){
    char name[64]; 
    /* resource/background/800_<row>_<col>_menu.tga installed v13 */
    name[0]=0;
    const char *pre="resource/background/800_";
    strcpy(name,pre); int l=strlen(name);
    name[l]=rows[r]; name[l+1]='_'; name[l+2]=cols[c]; name[l+3]=0;
    strcat(name,"_menu.tga");
    bg_tiles[i++]=eng->pfnPIC_Load(name,NULL,0,PIC_NOFLIP_TGA);
  }
}
static void draw_bg(int W,int H){
  load_bg();
  int tw=W/4, th=H/3;
  for(int r=0;r<3;r++) for(int c=0;c<4;c++){
    HIMAGE h=bg_tiles[r*4+c]; if(!h) continue;
    eng->pfnPIC_Set(h,255,255,255,255);
    eng->pfnPIC_Draw(c*tw,r*th,tw,th,NULL);
  }
}
/* shiny dithered gold plate: horizontal bands bronze->specular->bronze + checker dither */
static void __attribute__((unused)) gold_plate(int x,int y,int w,int h){
  static const unsigned char ramp[][3]={{74,48,8},{110,74,16},{146,108,32},{196,150,44},{238,196,80},{255,240,170},{238,196,80},{196,150,44},{146,108,32},{96,64,14}};
  int bands=10;
  for(int i=0;i<bands;i++){
    int yy=y+(h*i)/bands, hh=(h*(i+1))/bands-(h*i)/bands;
    eng->pfnFillRGBA(x,yy,w,hh,ramp[i][0],ramp[i][1],ramp[i][2],255);
  }
  /* dither speckle */
  for(int yy=y+2;yy<y+h-2;yy+=4) for(int xx=x+2+((yy>>2)&1)*2;xx<x+w-2;xx+=4)
    eng->pfnFillRGBA(xx,yy,1,1,255,226,120,90);
  /* bevel */
  eng->pfnFillRGBA(x,y,w,2,255,244,190,255);
  eng->pfnFillRGBA(x,y,2,h,255,244,190,255);
  eng->pfnFillRGBA(x,y+h-2,w,2,60,38,6,255);
  eng->pfnFillRGBA(x+w-2,y,2,h,60,38,6,255);
}
static void text_rgb(int x,int y,const char*s,int r,int g,int b){ eng->pfnDrawSetTextColor(r,g,b,255); eng->pfnDrawConsoleString(x,y,s); }
static void text_white(int x,int y,const char*s){ text_rgb(x,y,s,255,255,255); }
/* WON menu item: gold underlined text (OG yellow -> gold), no plate.
   hover: brighter gold + white underline. pressed: darker, offset +1,+1. */
static void menu_item(int x,int y,const char*s,int hover,int press){
  int w=(int)strlen(s)*8;
  if(press){ text_rgb(x+1,y+1,s,120,84,18); eng->pfnFillRGBA(x+1,y+13,w,1,96,64,14,255); return; }
  if(hover){ /* hover darker gold, white underline */
    text_rgb(x,y+1,s,70,46,6); text_rgb(x,y,s,184,132,28);
    eng->pfnFillRGBA(x,y+12,w,2,255,255,255,255); return;
  }
  /* shiny sparkling gold: bronze shadow, gold body, specular top pass */
  text_rgb(x,y+1,s,96,64,14);
  text_rgb(x,y,s,232,184,56);
  eng->pfnFillRGBA(x,y+12,w,1,255,226,120,255);
  /* subtle moving glint: 3 sparkle pixels sweep across text, phase by y */
  int gx = x + (int)((frame_no*2 + (unsigned)y*3) % (unsigned)(w+24)) - 12;
  if(gx>=x && gx<x+w){
    eng->pfnFillRGBA(gx,y+2,2,2,255,250,210,255);
    eng->pfnFillRGBA(gx-3,y+5,1,1,255,240,170,200);
    eng->pfnFillRGBA(gx+4,y+7,1,1,255,240,170,200);
  }
}

static int VidInit(void){ return 1; }
static void Init(void){ revealed=0; cursor=4; active=1; }
static void Shutdown(void){ active=0; }
static void SetActiveMenu(int a){ active=a; if(a){ /* keep revealed state per boot */ } }
static int IsVisible(void){ return active; }

static void Redraw(float t){
  (void)t; if(!active) return;
  int W=globals->scrWidth?globals->scrWidth:640;
  int H=globals->scrHeight?globals->scrHeight:480;
  frame_no++; draw_bg(W,H);
  /* OG WON: title HALF-LIFE white, top. Lambda in background art. */
  /* OG logo asset composited into background tiles (resource/logo.tga) */
  /* version bottom right small, OG position; ClockSrc engine credit */
  text_rgb(W-118,H-22,"ClockSrc v0.21",200,200,200);
  if(!revealed){
    text_rgb(W/2-88,H-64,"Click or press a button",160,160,160);
    return;
  }
  /* WON left menu exact order, gold underlined, gray description right of each.
     No highlight plate in menu; gold plate is dialogs only. */
  int x=64,y=110,dx=264;
  for(int i=0;i<NITEMS;i++){
    int yy=y+i*28;
    menu_item(x,yy,items[i].label,i==cursor,i==cursor&&pressed);
    text_rgb(dx,yy,items[i].hint,160,160,160);
  }
}
static void activate(void){
  if(!revealed){ revealed=1; eng->pfnPlayLocalSound("common/launch_upmenu1.wav"); return; }
  if(cursor==8){ eng->pfnClientCmd(1,"quit"); return; }
  if(cursor==0||cursor==1){ active=0; eng->pfnSetKeyDest(0); }
  eng->pfnClientCmd(1,items[cursor].cmd);
}
static void KeyEvent(int key,int down){
  if(!active) return;
  if(!revealed){ if(down) activate(); return; }
  if(key==K_ENTER||key==K_KP_ENTER||key==K_SPACE||key==K_JOY1||key==K_MOUSE1){
    if(down && !pressed){ pressed=1; eng->pfnPlayLocalSound("common/launch_selectmenu.wav"); }
    else if(!down && pressed){ pressed=0; activate(); }
    return;
  }
  if(!down) return;
  if(key==K_UPARROW||key=='w'){ cursor=(cursor+NITEMS-1)%NITEMS; eng->pfnPlayLocalSound("common/menu1.wav"); }
  else if(key==K_DOWNARROW||key=='s'){ cursor=(cursor+1)%NITEMS; eng->pfnPlayLocalSound("common/menu1.wav"); }
  else if(key==K_ESCAPE){ revealed=0; }
}
static void MouseMove(int x,int y){
  mouse_x=x; mouse_y=y;
  if(!revealed) return;
  int yy=110;
  for(int i=0;i<NITEMS;i++) if(y>=yy+i*28-4 && y<yy+i*28+20 && x>=56 && x<256 && cursor!=i){ cursor=i; eng->pfnPlayLocalSound("common/menu1.wav"); }
}
static void CharEvent(int key){ if(key==13) activate(); }
static int MouseInRect(void){ return 1; }
static void GetCursorPos(int*x,int*y){ *x=mouse_x; *y=mouse_y; }
static void SetCursorPos(int x,int y){ mouse_x=x; mouse_y=y; }
static void ShowCursor(int s){ (void)s; }
static void AddServerToList(struct netadr_s adr,const char*info){ (void)adr;(void)info; }
static int CreditsActive(void){ return 0; }
static void FinalCredits(void){}

int GetMenuAPI(UI_FUNCTIONS *p, ui_enginefuncs_t *e, ui_globalvars_t *g){
  if(!p||!e||!g) return 0;
  eng=e; globals=g;
  memset(p,0,sizeof(*p));
  p->pfnVidInit=VidInit; p->pfnInit=Init; p->pfnShutdown=Shutdown;
  p->pfnRedraw=Redraw; p->pfnKeyEvent=KeyEvent; p->pfnMouseMove=MouseMove;
  p->pfnSetActiveMenu=SetActiveMenu; p->pfnAddServerToList=AddServerToList;
  p->pfnGetCursorPos=GetCursorPos; p->pfnSetCursorPos=SetCursorPos;
  p->pfnShowCursor=ShowCursor; p->pfnCharEvent=CharEvent;
  p->pfnMouseInRect=MouseInRect; p->pfnIsVisible=IsVisible;
  p->pfnCreditsActive=CreditsActive; p->pfnFinalCredits=FinalCredits;
  return 1;
}
struct {const char *name; void *func;} lib_menu_exports[] = {
 { "GetMenuAPI", (void*)GetMenuAPI },
 { 0, 0 }
};
