#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/data/glider_data.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
static bool Fly(int plane,int scenery,float speed){
  Terrain t; t.SetStyle(scenery);
  World w; w.terrain=&t; w.turbulence=0.3f;
  Vec3 site,uphill; t.LaunchSite(&site,&uphill); w.wind=uphill*6.0f;
  const Vec3 p(site.x,site.y,site.z+25.0f);
  const Vec3 contour(-uphill.y,uphill.x,0);
  const Mat3 rot=Mat3::AxisAngle(Vec3(0,0,1),atan2f(contour.y,contour.x));
  Glider g; g.Init(PlaneDef(plane),p,rot); g.SetYawDamper(1.0f);
  float ch[10]={0}; g.SetControls(ch); g.Relaunch(p,rot,speed);
  const float dt=1.0f/200.0f;
  for(int i=1;i<=200*20;++i){ g.Update(dt,w); if(g.Crashed()) return false; }
  return true;
}
int main(){
  printf("plane/scene survival by launch speed (20 s, wind 6)\n");
  for(int p=0;p<PlaneCount();++p){
    for(int s=0;s<Terrain::kStyleCount;++s){
      printf("  %-7s %-7s:",PlaneInfo(p).name,Terrain::StyleAt(s).name);
      for(float v=9.0f;v<=16.0f;v+=1.0f) printf(" %2.0f%s",v,Fly(p,s,v)?"+":"-");
      printf("\n");
    }
  }
  return 0;
}
