#include <math.h>
#include <stdio.h>
#include "../src/content.h"
#include "../src/data/glider_data.h"
#include "../src/sim/flight.h"
#include "../src/terrain.h"
static void Fly(int plane,int scenery){
  Terrain t; t.SetStyle(scenery);
  World w; w.terrain=&t; w.turbulence=0.3f;
  Vec3 site,uphill; t.LaunchSite(&site,&uphill); w.wind=uphill*6.0f;
  const Vec3 p(site.x,site.y,site.z+25.0f);
  const Vec3 contour(-uphill.y,uphill.x,0);
  const Mat3 rot=Mat3::AxisAngle(Vec3(0,0,1),atan2f(contour.y,contour.x));
  Glider g; g.Init(PlaneDef(plane),p,rot); g.SetYawDamper(1.0f);
  float ch[10]={0}; g.SetControls(ch);
  g.Relaunch(p,rot,PlaneInfo(plane).launchSpeed);
  printf("%s / %s\n",PlaneInfo(plane).name,Terrain::StyleAt(scenery).name);
  const float dt=1.0f/200.0f;
  for(int i=1;i<=200*14;++i){
    g.Update(dt,w); const RigidBody& b=g.Body();
    if(i%200==0){
      const float gh=t.Height(b.pos.x,b.pos.y);
      printf("  t=%2.0f agl %6.1f speed %5.2f vz %+5.2f hdg %+6.1f x %6.1f y %6.1f\n",
        i*dt,b.pos.z-gh,g.Speed(),b.vel.z,
        atan2f(b.rot.RowX().y,b.rot.RowX().x)*57.2958f,b.pos.x,b.pos.y);
    }
    if(g.Crashed()){ printf("  crashed at %.1f s\n",i*dt); break; }
  }
}
int main(){ Fly(0,1); Fly(1,1); Fly(1,2); return 0; }
