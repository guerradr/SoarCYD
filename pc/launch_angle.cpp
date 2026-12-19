#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/data/glider_data.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
static bool Fly(int plane,int scenery,float speed,float pitchDeg){
  Terrain t; t.SetStyle(scenery);
  World w; w.terrain=&t; w.turbulence=0.3f;
  Vec3 site,uphill; t.LaunchSite(&site,&uphill); w.wind=uphill*6.0f;
  const Vec3 p(site.x,site.y,site.z+25.0f);
  const Vec3 contour(-uphill.y,uphill.x,0);
  const float hdg=atan2f(contour.y,contour.x);
  Mat3 rot=Mat3::AxisAngle(Vec3(0,0,1),hdg);
  rot=Mat3::AxisAngle(Vec3(0,1,0),-pitchDeg*0.0174533f)*rot;
  Glider g; g.Init(PlaneDef(plane),p,rot); g.SetYawDamper(1.0f);
  float ch[10]={0}; g.SetControls(ch); g.Relaunch(p,rot,speed);
  const float dt=1.0f/200.0f;
  for(int i=1;i<=200*20;++i){ g.Update(dt,w); if(g.Crashed()) return false; }
  return true;
}
int main(){
  for(float a=0;a<=12;a+=4){
    printf("pitch up %2.0f deg:",a);
    for(float v=8.0f;v<=12.0f;v+=1.0f) printf(" %2.0f%s",v,Fly(1,1,v,a)?"+":"-");
    printf("   (Ridge/Alpine)\n");
  }
  return 0;
}
