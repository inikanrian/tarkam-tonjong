#pragma once
#include <cmath>
#include <cstdlib>
#include <algorithm>
struct V { float x=0,z=0; };
inline V operator+(V a,V b){return {a.x+b.x,a.z+b.z};}
inline V operator-(V a,V b){return {a.x-b.x,a.z-b.z};}
inline V operator*(V a,float s){return {a.x*s,a.z*s};}
inline float len(V a){return std::sqrt(a.x*a.x+a.z*a.z);}
inline V norm(V a){float l=len(a);return l>0.001f?a*(1/l):V{};}
struct Player { V p,v,face; float stun=0,cool=0,run=0; };
struct Input { V move; bool sprint=false,shootHeld=false,pass=false,through=false,lob=false,one2=false,dribble=false; };
struct Game {
  Player pl[10];               // 0-4 kuning (kiper 0), 5-9 ungu (kiper 5)
  V b,bv; float by=0,bvy=0,time=240,charge=0,msg=0,stamina=1,burst=0,oneT=0;
  int score[2]={0,0},owner=-1,sel=3,oneFrom=-1,level=1;
  static int team(int i){return i/5;}
  static float dir(int t){return t?-1.f:1.f;}
  V home(int i){
    static const V f[5]={{-28,0},{-18,-7},{-18,7},{-7,-10},{-2,3}};
    V h=f[i%5]; h.x*=dir(team(i)); return h;
  }
  void kickoff(int t){
    for(int i=0;i<10;i++){pl[i]=Player();pl[i].p=home(i);pl[i].face={dir(team(i)),0};}
    owner=t*5+4; pl[owner].p={-dir(t),0}; b={}; bv={}; by=bvy=0; sel=4; oneFrom=-1; charge=0;
  }
  void reset(int lv){level=lv;score[0]=score[1]=0;time=240;stamina=1;kickoff(0);}
  void kick(V d,float power,float up){
    if(owner<0)return;
    pl[owner].cool=.45f; bv=norm(d)*power; bvy=up; b=pl[owner].p+norm(d)*1.1f; owner=-1;
  }
  int mate(int i,V aim,bool forward){
    int best=-1; float bs=-1e9f;
    for(int j=team(i)*5;j<team(i)*5+5;j++){
      if(j==i||j%5==0)continue;
      V d=pl[j].p-pl[i].p; V n=norm(d),a=norm(aim);
      float s=(n.x*a.x+n.z*a.z)*20-len(d)*.3f+(forward?d.x*dir(team(i))*.6f:0);
      if(s>bs){bs=s;best=j;}
    }
    return best;
  }
  void passTo(int j,float lead,float up){
    V t=pl[j].p+pl[j].v*.4f; t.x+=lead*dir(team(j));
    V d=t-pl[owner].p; float l=len(d);
    kick(d,up>0?l*.8f+4:std::min(30.f,l*1.3f+7),up);
    if(team(j)==0)sel=j;
  }
  void shoot(int i,V aim,float c){
    V goal={30*dir(team(i)),std::clamp(aim.z*4,-3.3f,3.3f)};
    kick(goal-pl[i].p,20+c*18,2+c*6);
  }
  void tackle(int i){
    Player&p=pl[i]; if(p.cool>0)return; p.cool=.9f;
    p.p=p.p+p.face*1.2f;
    if(owner>=0&&team(owner)!=team(i)&&len(pl[owner].p-p.p)<1.9f){pl[owner].stun=.8f;pl[owner].cool=.8f;owner=i;}
  }
  void steer(Player&p,V want,float speed,float dt){
    p.v=p.v+(norm(want)*speed-p.v)*std::min(1.f,dt*9);
    if(p.stun>0)p.v={};
    p.p=p.p+p.v*dt; p.p.x=std::clamp(p.p.x,-31.f,31.f); p.p.z=std::clamp(p.p.z,-20.f,20.f);
    if(len(p.v)>.5f){p.face=norm(p.v);p.run+=len(p.v)*dt*1.8f;}
  }
  void human(const Input&in,float dt){
    Player&p=pl[sel]; bool moving=len(in.move)>.15f;
    bool spr=in.sprint&&stamina>.05f&&moving;
    stamina=std::clamp(stamina+(spr?-.2f:.1f)*dt,0.f,1.f);
    if(in.dribble&&owner==sel&&stamina>.15f){burst=.35f;stamina-=.15f;}
    steer(p,moving?in.move:V{},(spr?11.f:8.f)+(burst>0?6.f:0.f),dt);
    V aim=moving?in.move:p.face;
    if(owner==sel){
      if(in.shootHeld)charge=std::min(1.f,charge+dt*1.4f);
      else if(charge>0){shoot(sel,aim,charge);charge=0;}
      if(owner!=sel)return;
      int i=sel,j=mate(sel,aim,in.through); if(j<0)return;
      if(in.pass)passTo(j,0,0);
      else if(in.through)passTo(j,5,0);
      else if(in.lob)passTo(j,2,9);
      else if(in.one2){passTo(j,0,0);oneFrom=i;oneT=2;}
    } else {
      charge=0;
      if(in.shootHeld)tackle(sel);
      if(in.pass){ int best=sel; float bd=1e9f;
        for(int i=1;i<5;i++){float d=len(pl[i].p-b);if(i!=sel&&d<bd){bd=d;best=i;}}
        sel=best; }
    }
  }
  void ai(int i,float dt){
    Player&p=pl[i]; int t=team(i); float d=dir(t);
    float speed=t?5.8f+level*1.1f:7.2f;
    if(i%5==0){
      V target={-28.5f*d,std::clamp(b.z*.6f,-3.5f,3.5f)};
      if(len(b-p.p)<6&&owner<0)target=b;
      steer(p,len(target-p.p)>.3f?target-p.p:V{},t?5+level*1.5f:7.5f,dt);
      if(owner==i&&p.cool<=0){int j=mate(i,{d,0},true);passTo(j,0,7);}
      return;
    }
    if(owner==i){
      V goal={30*d,0};
      if(len(goal-p.p)<15){shoot(i,{0,(rand()%200-100)/100.f},.3f+level*.2f);return;}
      for(int k=(1-t)*5;k<(1-t)*5+5;k++)
        if(len(pl[k].p-p.p)<3&&p.cool<=0){passTo(mate(i,{d,0},true),2,0);return;}
      steer(p,goal-p.p,speed,dt); return;
    }
    bool nearest=true;
    for(int k=t*5+1;k<t*5+5;k++) if(k!=i&&!(t==0&&k==sel)&&len(pl[k].p-b)<len(p.p-b))nearest=false;
    bool ours=owner>=0&&team(owner)==t;
    V target=home(i);
    if(nearest&&!ours)target=b+bv*.2f;
    else { target.x+=b.x*.7f+(ours?9*d:0); target.z+=b.z*.3f; }
    steer(p,len(target-p.p)>.4f?target-p.p:V{},speed,dt);
    if(owner>=0&&!ours&&len(pl[owner].p-p.p)<1.6f&&rand()%100<1+level*2)tackle(i);
  }
  void update(const Input&in,float dt){
    if(msg>0){msg-=dt; if(msg<=0&&time>0)kickoff(b.x>0?1:0); return;}
    if(time<=0)return;
    float old=time; time=std::max(0.f,time-dt); if(old>120&&time<=120){kickoff(1);msg=0;return;} burst-=dt; oneT-=dt;
    for(auto&p:pl){p.stun-=dt;p.cool-=dt;}
    human(in,dt);
    for(int i=0;i<10;i++)if(i!=sel)ai(i,dt);
    for(int i=0;i<10;i++)for(int j=i+1;j<10;j++){
      V d=pl[j].p-pl[i].p; float l=len(d);
      if(l<1&&l>0){V push=norm(d)*((1-l)*.5f);pl[i].p=pl[i].p-push;pl[j].p=pl[j].p+push;}
    }
    if(owner>=0){
      b=pl[owner].p+pl[owner].face*.9f; bv=pl[owner].v; by=bvy=0;
    } else {
      b=b+bv*dt; bvy-=20*dt; by+=bvy*dt;
      if(by<0){by=0;bvy=bvy<-2?-bvy*.55f:0;}
      bv=bv*std::exp(-(by>0?.15f:.8f)*dt);
      for(int i=0;i<10;i++){
        bool gk=i%5==0; V d=b-pl[i].p; float l=len(d);
        if(pl[i].cool>0||pl[i].stun>0||l>(gk?1.5f:1.f)||by>(gk?3.f:2.f))continue;
        if(len(bv)>(gk?24+level*3:22)){bv=norm(d)*(len(bv)*.4f);pl[i].cool=.3f;}  // pantul
        else {owner=i;if(team(i)==0&&!gk)sel=i;
          if(oneFrom>=0&&team(i)==0&&i!=oneFrom&&oneT>0){int f=oneFrom;oneFrom=-1;passTo(f,5,0);}}
        break;
      }
    }
    // tiang gawang
    for(float gx:{-30.f,30.f})for(float gz:{-4.f,4.f}){
      V d=b-V{gx,gz}; float l=len(d);
      if(owner<0&&l<.5f&&by<3.2f){V n=norm(d);float dot=bv.x*n.x+bv.z*n.z;bv=bv-n*(1.7f*dot);b=V{gx,gz}+n*.5f;}
    }
    if(std::fabs(b.x)>30){
      if(std::fabs(b.z)<4&&by<3){score[b.x>0?0:1]++;owner=-1;msg=2.5f;return;}
      b.x=std::clamp(b.x,-30.f,30.f); bv.x*=-.6f; if(owner>=0){pl[owner].p.x=std::clamp(pl[owner].p.x,-29.f,29.f);}
    }
    if(std::fabs(b.z)>19){b.z=std::clamp(b.z,-19.f,19.f);bv.z*=-.6f;}
  }
};
