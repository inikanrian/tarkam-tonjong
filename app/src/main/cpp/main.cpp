#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <ctime>
#include <cstdio>
#include "game.h"

static EGLDisplay dpy; static EGLSurface surf=EGL_NO_SURFACE; static EGLContext ctx;
static int W=1,H=1; static float UW=2400, camX=0, camZ=-2.7f;
static GLint uP,uS,uC,uM,uA,uCam,uUW,uR,uCz,uDir;
static Game g; static Input in; static int state=0, level=1;   // 0 menu, 1 main, 2 pause

static const char* VS=R"(#version 300 es
layout(location=0)in vec3 a; layout(location=1)in float l;
uniform vec3 p,s,dir; uniform int m; uniform float asp,camx,camz,uw; out float sh; out vec2 q;
void main(){
  q=a.xy*2.0; sh=l; vec3 w=a*s+p;
  if(m==2){vec3 u=normalize(dir); vec3 t=abs(u.y)>.9?vec3(1,0,0):normalize(cross(vec3(0,1,0),u)); vec3 b=cross(u,t);
    w=p+t*(a.x*s.x)+u*(a.y*s.y)+b*(a.z*s.z);}
  if(m==1){sh=1.0; gl_Position=vec4(w.x/uw*2.0-1.0,1.0-w.y/1080.0*2.0,0,1);return;}
  vec3 e=w-vec3(camx,11.3,camz+21.2); float c=0.883,n=0.469;
  float y=e.y*c-e.z*n, d=-e.y*n-e.z*c;
  gl_Position=vec4(e.x*2.4/asp,y*2.4,d*1.01-2.0,d);
})";
static const char* FS=R"(#version 300 es
precision mediump float; uniform vec4 col; uniform int rnd; in float sh; in vec2 q; out vec4 o;
void main(){ float r=dot(q,q); if((rnd>0&&r>1.0)||(rnd==2&&r<0.9)||(rnd==3&&r<0.5))discard; o=vec4(col.rgb*sh,col.a);} )";

static void draw(int mode,float x,float y,float z,float sx,float sy,float sz,unsigned c,float a=1,int round=0){
  glUniform1i(uM,mode);glUniform1i(uR,round);glUniform3f(uP,x,y,z);glUniform3f(uS,sx,sy,sz);
  glUniform4f(uC,(c>>16&255)/255.f,(c>>8&255)/255.f,(c&255)/255.f,a);
  if(mode==1)glDrawArrays(GL_TRIANGLES,0,6); else if(mode==2)glDrawArrays(GL_TRIANGLES,36,SPH_N); else glDrawArrays(GL_TRIANGLES,0,36);
}
static const int SPH_N=12*16*6;
static void box(float x,float y,float z,float sx,float sy,float sz,unsigned c){draw(0,x,y,z,sx,sy,sz,c);}
static void rect(float cx,float cy,float w,float h,unsigned c,float a=1,int r=0){draw(1,cx,cy,0,w,h,1,c,a,r);}
static void ell(float x,float y,float z,float sx,float sy,float sz,unsigned c){glUniform3f(uDir,0,1,0);draw(2,x,y,z,sx,sy,sz,c);}
static void sph(float x,float y,float z,float r,unsigned c){ell(x,y,z,r*2,r*2,r*2,c);}
static void cap(float x,float y,float z,float X,float Y,float Z,float r,unsigned c){float dx=X-x,dy=Y-y,dz=Z-z,l=sqrtf(dx*dx+dy*dy+dz*dz)+1e-4f;glUniform3f(uDir,dx/l,dy/l,dz/l);draw(2,(x+X)/2,(y+Y)/2,(z+Z)/2,r*2,l+r*1.2f,r*2,c);}
static void text(const char*s,float cx,float cy,float px,unsigned c){
  static const int L[26]={025755,065656,034443,065556,074647,074644,034553,055755,072227,011152,055655,044447,057755,
    065555,025552,065644,025563,065655,034216,072222,055557,055552,055775,055255,055222,071247};
  static const int D[10]={075557,026227,071747,071717,055711,074717,074757,071111,075757,075717};
  int n=0; while(s[n])n++;
  float x=cx-(n*4-1)*px/2;
  for(int i=0;i<n;i++,x+=4*px){
    char ch=s[i]; static const int LO[26]={003557,044656,003443,011353,002743,0,035316,0,020222,0,045655,062227,005775,006555,002552,006564,0,003444,003616,027223,005553,0,0,0,0,0};
    int bits=ch>='a'&&ch<='z'?LO[ch-'a']:ch>='A'&&ch<='Z'?L[ch-'A']:ch>='0'&&ch<='9'?D[ch-'0']:ch=='-'?000700:ch==':'?002020:ch=='.'?000002:0;
    for(int r=0;r<5;r++)for(int k=0;k<3;k++)
      if(bits>>((4-r)*3+2-k)&1)rect(x+(k+.5f)*px,cy+(r-2)*px,px,px,c);
  }
}

struct Btn{float dx,dy,r;const char*label;unsigned col;};  // dari tepi kanan bawah, ukuran referensi 2400x1080
static const Btn BT[7]={{290,170,85,"oper",0x9bb8f5},{450,320,77,"tembak",0xf5a6d8},{130,320,76,"lambung",0xf58a80},
  {290,470,78,"terobosan",0x86e0b4},{500,115,62,"lari",0xe0c090},{650,225,60,"gocek",0xe0c090},{490,515,60,"satu-dua",0xe0c090}};
static V joyC={250,790}, joy;
static float rnd(int i){float v=sinf(i*12.9898f)*43758.5453f;return v-floorf(v);}
static void line3(float x,float y,float z,float X,float Y,float Z,float t,unsigned c,int n){
  cap(x,y,z,X,Y,Z,t*.5f,c);
}
static void flat(float x,float z,float w,float d,unsigned c,float y=-.39f){box(x,y,z,w,.01f,d,c);}
static void tree(float x,float z,int i){
  float h=4+rnd(i)*3; cap(x,-.4f,z,x+(rnd(i+3)-.5f),h,z,.22f,0x6b4423);
  for(int k=0;k<7;k++)ell(x+(rnd(i+k)-.5f)*3,h+(rnd(i+k+9)-.5f)*2,z+(rnd(i+k+17)-.5f)*3,2.4f,1.5f,2.4f,k%3?0x2e7d32:0x5a9e32);
}
static void scene(){
  camX+=(std::clamp(g.b.x,-24.f,24.f)-camX)*.08f; camZ+=(std::clamp(g.b.z,-6.f,8.f)*.6f-2.7f-camZ)*.08f;
  glUniform1f(uCam,camX); glUniform1f(uCz,camZ); glEnable(GL_DEPTH_TEST);
  box(0,-1,0,120,1,90,0x5c9430); box(0,-.45f,0,64,.1f,41,0xc97c38);
  for(int i=0;i<350;i++)ell(rnd(i)*62-31,-.42f,rnd(i+500)*39-19.5f,.6f+rnd(i+7)*2.6f,.08f,.5f+rnd(i+3)*1.4f,i&1?0xb86e30:0xd28840);
  for(int i=0;i<45;i++){float x=rnd(i+40)*60-30,z=rnd(i+90)*37-18.5f;
    for(int k=0;k<7;k++){ell(x+rnd(i*7+k)*2.4f,-.41f,z+rnd(i*9+k)*1.6f,1.1f,.07f,.7f,0x7a9a30);cap(x+rnd(i+k*31)*2,-.4f,z+rnd(i+k*57),x+rnd(i+k*31)*2+.08f,-.18f,z+rnd(i+k*57),.035f,0x4f8a20);}}
  const unsigned W_=0xf2ead8;
  for(float z:{-19.f,19.f})flat(0,z,60,.14f,W_,-.37f);
  for(float x:{-30.f,0.f,30.f})flat(x,0,.14f,38,W_,-.37f);
  for(int i=0;i<90;i++){float t=i*.0698f;flat(cosf(t)*5.5f,sinf(t)*5.5f,.25f,.2f,W_,-.37f);}
  for(float sx:{-1.f,1.f}){
    flat(sx*22,0,.14f,20,W_,-.37f); for(float z:{-10.f,10.f})flat(sx*26,z,8,.14f,W_,-.37f);
    float f=sx*30,bk=sx*32.8f;
    for(float z:{-4.f,4.f}){box(f,1.3f,z,.2f,3.4f,.2f,0xd8c890);line3(f,3,z,bk,-.3f,z,.09f,0xbfb59a,24);}
    box(f,3,0,.2f,.2f,8.2f,0xd8c890); box(bk,-.3f,0,.12f,.12f,8,0xbfb59a);
    for(int i=1;i<10;i++)line3(f,3,-4+i*.8f,bk,-.3f,-4+i*.8f,.035f,0xdddddd,28);
    for(int i=1;i<7;i++){float k=i/7.f;box(f+(bk-f)*k,3-3.3f*k,0,.035f,.035f,8,0xdddddd);}
  }
  for(int i=0;i<90;i++)tree(-44+i%30*3+rnd(i)*2,-31-i/30*4.f,i);
  for(int i=0;i<60;i++)tree((i&1?1:-1)*(36+rnd(i+200)*8),-24+rnd(i+300)*46,i+100);
  for(int i=0;i<250;i++){float x=rnd(i+800)*90-45,z=-20-rnd(i+900)*8;cap(x,-.45f,z,x+.1f,-.1f+rnd(i)*.3f,z,.07f,0x3f7d24);}
  for(int i=-2;i<=2;i++){float x=i*17.f;
    box(x,1.3f,-28,6.5f,3.4f,3,i&1?0xa9c4c8:0xb8b4ac); box(x,3.4f,-28,7.6f,.8f,4,0xb8502c); box(x,4,-28,6,.6f,2.5f,0xc4603a);
    box(x,.6f,-26.4f,1.1f,2,.1f,0x2f6670); for(float w:{-2.f,2.f})box(x+w,1.6f,-26.4f,1,.9f,.1f,0x26344a);}
  box(12,.3f,-23,6,1.4f,1.2f,0x8a5a30); for(int i=0;i<10;i++){box(9.3f+i*.6f,2.8f,-23,.6f,.25f,2,i&1?0xf5f5f0:0x238a8a);box(9.5f+i*.55f,1.2f,-22.5f,.25f,.45f,.25f,i%3?0xcc4433:0xe8c030);}
  for(float x:{9.2f,14.8f})box(x,1.2f,-22.5f,.15f,3,.15f,0x6b4423);
  static const unsigned cl[6]={0xdd4433,0xf5f0dd,0x3a78c0,0xf0c030,0x60b070,0xe080a8};
  box(4,2,-24,6,.05f,.05f,0x333333); for(int i=0;i<6;i++)box(1.5f+i,1.4f,-24,.7f,1.1f,.1f,cl[i]);
  for(float x=-34;x<=34;x+=1.4f)box(x,.1f,-24.8f,.14f,1.3f,.14f,0xc9a85c);
  box(0,.4f,-24.8f,68,.1f,.08f,0xc9a85c);
  for(float x:{-6.f,7.f}){for(float w:{-.7f,.7f})for(int i=0;i<12;i++)box(x+w+cosf(i*.52f)*.5f,.1f+sinf(i*.52f)*.5f,-21.5f,.1f,.1f,.1f,0x222222);
    line3(x-.7f,.1f,-21.5f,x,.8f,-21.5f,.1f,0xcc3322,8);line3(x,.8f,-21.5f,x+.7f,.1f,-21.5f,.1f,0xcc3322,8);}
  box(-12,0,-21,9,.2f,.8f,0x9a6a38);
  for(int i=0;i<14;i++){bool sit=i<6;float x=sit?-15.5f+i*1.4f:18+i,y=sit?.3f:.4f,z=sit?-21.f:-21.5f;
    cap(x,y-.7f,z,x,y,z,.2f,0x333344);cap(x,y,z,x,y+.55f,z,.3f,cl[i%6]);sph(x,y+.95f,z,.24f,0xc68a5e);ell(x,y+1.08f,z-.04f,.5f,.3f,.5f,0x241812);}
  for(int i=0;i<10;i++){
    Player&p=g.pl[i]; float x=p.p.x,z=p.p.z,fx=p.face.x,fz=p.face.z,sw=sinf(p.run)*(len(p.v)>.5f?.35f:0);
    unsigned shirt=i%5==0?(i?0xdd4477:0x2fa8e0):i<5?0xf5c518:0x7a2ca8, pants=i<5?0x145240:0x2a2438, skin=0xc68a5e;
    ell(x+.35f,-.41f,z+.15f,1.5f,.06f,.8f,0x9a5c28);
    if(i==g.sel)for(int k=0;k<24;k++)ell(x+cosf(k*.262f)*1.1f,-.4f,z+sinf(k*.262f)*1.1f,.3f,.06f,.3f,0xffe030);
    if(p.stun>0){cap(x-.6f,-.1f,z,x+.5f,-.1f,z,.32f,shirt);cap(x-1.3f,-.15f,z,x-.6f,-.1f,z,.2f,pants);sph(x+.95f,-.05f,z,.27f,skin);continue;}
    for(int s:{-1,1}){
      float step=(p.cool>.2f&&s>0)?.8f:sw*s, lx=x-fz*.2f*s, lz=z+fx*.2f*s;
      cap(lx,.62f,lz,lx+fx*step*.55f,.18f,lz+fz*step*.55f,.19f,pants);
      cap(lx+fx*step*.55f,.22f,lz+fz*step*.55f,lx+fx*step,-.22f,lz+fz*step,.13f,skin);
      cap(lx+fx*(step-.05f),-.32f,lz+fz*(step-.05f),lx+fx*(step+.28f),-.34f,lz+fz*(step+.28f),.13f,0xf0f0f0);
      cap(x-fz*.42f*s,1.32f,z+fx*.42f*s,x-fz*.52f*s-fx*step*.45f,.72f,z+fx*.52f*s-fz*step*.45f,.13f,skin);
      cap(x-fz*.42f*s,1.36f,z+fx*.42f*s,x-fz*.48f*s-fx*step*.22f,1.05f,z+fx*.48f*s-fz*step*.22f,.17f,shirt);
    }
    cap(x,.62f,z,x+fx*.06f,1.38f,z+fz*.06f,.36f,shirt); sph(x+fx*.1f,1.78f,z+fz*.1f,.29f,skin); ell(x-fx*.05f,1.94f,z-fz*.05f,.62f,.42f,.62f,i%4==3?0x8a5a2a:0x17100e);
  }
  ell(g.b.x+.2f,-.41f,g.b.z,.7f,.06f,.45f,0x9a5c28);
  sph(g.b.x,g.by-.1f,g.b.z,.26f,0xffffff); for(int k=0;k<5;k++){float a=g.b.x*2+k*1.256f;sph(g.b.x+cosf(a)*.2f,g.by-.1f+sinf(k*2.3f)*.14f,g.b.z+sinf(a)*.2f,.09f,0x222222);}
}
static void label(const char*s,float x,float y,float px,unsigned c=0xffffff){text(s,x+px*.6f,y+px*.6f,px,0x2a1608);text(s,x,y,px,c);}
static void seg(float x,float y,float X,float Y,unsigned c){for(int i=0;i<=16;i++)rect(x+(X-x)*i/16.f,y+(Y-y)*i/16.f,11,11,c,1,1);}
static void hud(){
  glDisable(GL_DEPTH_TEST); char s[48]; float m=UW/2;
  if(state==0){
    rect(m,540,UW,1080,0x103018,.75f);
    label("SEPAK BOLA KAMPUNG 3D",m,200,18,0xffd43b); label("KP. TONJONG - KP. CIGASONG",m,350,10);
    static const char*LV[3]={"MUDAH","SEDANG","SULIT"};
    const char*item[3]={"MAIN GAME",LV[level],"KELUAR"};
    for(int i=0;i<3;i++){rect(m,520+i*170,700,130,0x8a5a2b);label(item[i],m,520+i*170,12);}
    return;
  }
  // nama di atas pemain terpilih
  static const char*NM[5]={"DEDI","UJANG","BUDI","ASEP","UCUP"};
  Player&p=g.pl[g.sel]; float ey=3-11.3f, ez=p.p.z-camZ-21.2f, d=-ey*.469f-ez*.883f;
  float px=m+(p.p.x-camX)*1296/d, py=540-(ey*.883f-ez*.469f)*1296/d;
  label("RAFAEL",px,py-90,7,0xffe14a); label(NM[g.sel%5],px,py-52,6);
  for(int i=0;i<5;i++)rect(px,py-24+i*6,44-i*9,6,0xffe14a);
  // papan skor
  rect(m-226,62,248,68,0xfcbf24); text("KP. TONJONG",m-226,62,6,0x2a1608);
  rect(m+224,62,244,68,0x8a39a8); label("KP. CIGASONG",m+224,62,5);
  rect(m,61,208,84,0x2a1608); rect(m,61,196,72,0xfff3d8); snprintf(s,48,"%d - %d",g.score[0],g.score[1]); text(s,m,61,13,0x2a1608);
  rect(m-205,110,200,26,0x3a2414,.9f); rect(m+205,110,200,26,0x3a2414,.9f);
  rect(m-385,60,84,84,0x2a1608,1,1); rect(m-385,60,72,72,0x1f6a50,1,1);
  for(V o:{V{-14,10},V{14,10},V{0,-10}})rect(m-385+o.x,60+o.z,28,28,0xf5d470,1,1);
  rect(m+385,60,84,84,0x2a1608,1,1); rect(m+385,60,72,72,0xe8ddf5,1,1); rect(m+385,66,50,46,0x5a1c78,1,1); rect(m+385,40,34,14,0x4a9a38,1,1);
  rect(m-360,110,56,56,0x2a1608,1,1); rect(m-360,110,38,34,0xf08830,1,1); rect(m+360,112,56,56,0x2a1608,1,1); rect(m+360,112,38,22,0xf0c060,1,1);
  int el=(int)(240-g.time); snprintf(s,48,"16:%02d",el/4); label(s,m-245,145,7);
  rect(m,144,378,12,0x3a2414,.85f); rect(m-185+370*el/240.f,144,24,24,0xffe070,1,1);
  label("SIANG",m+260,145,7); label(g.time>120?"BABAK 1":"BABAK 2",m,180,5);
  // minimap
  rect(185,117,290,177,0x1c1408,.6f); rect(185,117,3,157,0xcccccc,.6f); rect(185,117,50,50,0xcccccc,.7f,2);
  for(int i=0;i<10;i++)rect(185+g.pl[i].p.x*4.5f,117+g.pl[i].p.z*4,15,15,i<5?0xfcbf24:0xcc55ff,1,1);
  rect(185+g.b.x*4.5f,117+g.b.z*4,17,17,0xffffff,1,1);
  // pemain, stamina, pause
  rect(UW-306,66,328,78,0x2a1608,.75f); label(NM[g.sel%5],UW-400,56,7,0xfcbf24);
  rect(UW-448+142*g.stamina,86,284*g.stamina,12,0x80e890);
  rect(UW-75,75,90,90,0x3a2a14,.6f,1); rect(UW-75,75,90,90,0xe8d8b0,.8f,2); for(float o:{-10.f,10.f})rect(UW-75+o,75,11,34,0xffffff);
  if(g.charge>0)rect(m,215,500*g.charge,20,0xff7733);
  rect(joyC.x,joyC.z,296,296,0x3a2008,.35f,1); rect(joyC.x,joyC.z,296,296,0xf0d0a0,.5f,2);
  rect(joyC.x+joy.x*90,joyC.z+joy.z*90,120,120,0xf0d8b8,.65f,1);
  for(int i=0;i<7;i++){const Btn&b=BT[i];float x=UW-b.dx,y=1080-b.dy,iy=y-18;
    rect(x,y,b.r*2,b.r*2,0x3a2008,.6f,1); rect(x,y,b.r*2,b.r*2,b.col,.8f,2);
    if(i==0){seg(x-23,iy-23,x+23,iy+23,b.col);seg(x+23,iy-23,x-23,iy+23,b.col);}
    if(i==1){seg(x-21,iy-21,x+21,iy-21,b.col);seg(x-21,iy+21,x+21,iy+21,b.col);seg(x-21,iy-21,x-21,iy+21,b.col);seg(x+21,iy-21,x+21,iy+21,b.col);}
    if(i==2)rect(x,iy,56,56,b.col,1,3);
    if(i==3){seg(x,iy-26,x-25,iy+19,b.col);seg(x,iy-26,x+25,iy+19,b.col);seg(x-25,iy+19,x+25,iy+19,b.col);}
    if(i>3)label(i==4?"R1":i==5?"R2":"L1",x,y-14,7);
    label(b.label,x,y+(i<4?38:26),i<4?4:3.5f);
  }
  if(g.msg>0)label("GOL!",m,450,50,0xffee33);
  if(g.time<=0){label("SELESAI",m,450,30);label("TEKAN PAUSE",m,650,10);}
  if(state==2){rect(m,540,900,500,0x000000,.8f);label("LANJUT",m,430,18);label("MENU",m,650,18);}
}
static bool hit(V t,float x,float y,float r){return len(t-V{x,y})<r;}
static int32_t onInput(android_app*app,AInputEvent*e){
  if(AInputEvent_getType(e)!=AINPUT_EVENT_TYPE_MOTION)return 0;
  int a=AMotionEvent_getAction(e),act=a&AMOTION_EVENT_ACTION_MASK,idx=a>>AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
  bool down=act==AMOTION_EVENT_ACTION_DOWN||act==AMOTION_EVENT_ACTION_POINTER_DOWN;
  bool up=act==AMOTION_EVENT_ACTION_UP||act==AMOTION_EVENT_ACTION_POINTER_UP;
  float k=1080.f/H, m=UW/2;
  joy={}; in.sprint=in.shootHeld=false;
  for(size_t i=0;i<AMotionEvent_getPointerCount(e);i++){
    V t={AMotionEvent_getX(e,i)*k,AMotionEvent_getY(e,i)*k};
    bool fresh=down&&(int)i==idx;
    if(act==AMOTION_EVENT_ACTION_CANCEL||(up&&(act==AMOTION_EVENT_ACTION_UP||(int)i==idx)))continue;
    if(state==0){ if(!fresh)continue;
      if(hit(t,t.x,520,66)&&fabsf(t.x-m)<350){g.reset(level);state=1;}
      else if(fabsf(t.z-690)<66)level=(level+1)%3;
      else if(fabsf(t.z-860)<66)ANativeActivity_finish(app->activity);
    } else if(state==2){ if(fresh)state=t.z<540?1:0; }
    else if(fresh&&hit(t,UW-75,75,75))state=2;
    else if(t.x<UW*.4f){V d=(t-joyC)*(1/120.f);joy=len(d)>1?norm(d):d;}
    else for(int b=0;b<7;b++) if(hit(t,UW-BT[b].dx,1080-BT[b].dy,BT[b].r)){
      if(b==1)in.shootHeld=true; if(b==4)in.sprint=true;
      if(fresh){if(b==0)in.pass=true;if(b==2)in.lob=true;if(b==3)in.through=true;if(b==5)in.dribble=true;if(b==6)in.one2=true;}
    }
  }
  in.move=joy; return 1;
}
static void initGL(ANativeWindow*w){
  dpy=eglGetDisplay(EGL_DEFAULT_DISPLAY);eglInitialize(dpy,0,0);
  const EGLint at[]={EGL_RENDERABLE_TYPE,0x40,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
  const EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
  EGLConfig c;EGLint n;eglChooseConfig(dpy,at,&c,1,&n);
  surf=eglCreateWindowSurface(dpy,c,w,0);ctx=eglCreateContext(dpy,c,0,ca);eglMakeCurrent(dpy,surf,surf,ctx);
  GLuint pr=glCreateProgram();
  for(int i=0;i<2;i++){GLuint sh=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);const char*src=i?FS:VS;
    glShaderSource(sh,1,&src,0);glCompileShader(sh);glAttachShader(pr,sh);}
  glLinkProgram(pr);glUseProgram(pr);
  auto U=[&](const char*s){return glGetUniformLocation(pr,s);};
  uP=U("p");uS=U("s");uC=U("col");uM=U("m");uA=U("asp");uCam=U("camx");uUW=U("uw");uR=U("rnd");uCz=U("camz");uDir=U("dir");
  // kubus: 6 sisi, x y z terang. Sisi pertama (depan) juga dipakai sebagai kotak 2D
  static float v[(36+SPH_N)*4];int o=0;const int axis[6]={2,1,0,0,1,2},sg[6]={1,1,1,-1,-1,-1};
  const float light[6]={.82f,1,.7f,.6f,.4f,.5f},q[6][2]={{-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1}};
  for(int f=0;f<6;f++)for(int i=0;i<6;i++){float p[3];int ax=axis[f];p[ax]=.5f*sg[f];
    p[(ax+1)%3]=.5f*q[i][0];p[(ax+2)%3]=.5f*q[i][1];
    for(int j=0;j<3;j++)v[o++]=p[j];v[o++]=light[f];}
  for(int i=0;i<12;i++)for(int j=0;j<16;j++)for(int k=0;k<6;k++){
    int ii=i+(k==1||k==2||k==4),jj=j+(k==2||k==4||k==5);
    float th=ii*3.14159f/12,ph=jj*6.28318f/16;
    float px=sinf(th)*cosf(ph),py=cosf(th),pz=sinf(th)*sinf(ph);
    v[o++]=px*.5f;v[o++]=py*.5f;v[o++]=pz*.5f;v[o++]=.45f+.55f*(py*.5f+.5f);}
  GLuint vb;glGenBuffers(1,&vb);glBindBuffer(GL_ARRAY_BUFFER,vb);glBufferData(GL_ARRAY_BUFFER,sizeof v,v,GL_STATIC_DRAW);
  glVertexAttribPointer(0,3,GL_FLOAT,0,16,0);glVertexAttribPointer(1,1,GL_FLOAT,0,16,(void*)12);
  glEnableVertexAttribArray(0);glEnableVertexAttribArray(1);
  glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}
static void onCmd(android_app*app,int32_t cmd){
  if(cmd==APP_CMD_INIT_WINDOW&&app->window)initGL(app->window);
  if(cmd==APP_CMD_TERM_WINDOW&&surf!=EGL_NO_SURFACE){
    eglMakeCurrent(dpy,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(dpy,ctx);eglDestroySurface(dpy,surf);eglTerminate(dpy);surf=EGL_NO_SURFACE;
    if(state==1)state=2;
  }
}
static double now(){timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
void android_main(android_app*app){
  app->onAppCmd=onCmd;app->onInputEvent=onInput;g.reset(1);double last=now();
  while(!app->destroyRequested){
    int ev;android_poll_source*src;
    while(ALooper_pollOnce(surf==EGL_NO_SURFACE?-1:0,0,&ev,(void**)&src)>=0){
      if(src)src->process(app,src);
      if(app->destroyRequested)return;
    }
    if(surf==EGL_NO_SURFACE)continue;
    double t=now();float dt=std::min(.033,t-last);last=t;
    if(state==1){g.update(in,dt);in.pass=in.lob=in.through=in.dribble=in.one2=false;}
    eglQuerySurface(dpy,surf,EGL_WIDTH,&W);eglQuerySurface(dpy,surf,EGL_HEIGHT,&H);
    glViewport(0,0,W,H);UW=1080.f*W/H;glUniform1f(uA,(float)W/H);glUniform1f(uUW,UW);
    glClearColor(.35f,.6f,.3f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    scene();hud();eglSwapBuffers(dpy,surf);
  }
}
