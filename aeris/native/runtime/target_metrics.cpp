// Batch Aim target metrics. Eligibility, target lock and input policy stay in
// the validated agent; this only replaces repeated vector/projection math.
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
struct Vec3 { double x, y, z; };
Vec3 read(const double *p) { return {p[0], p[1], p[2]}; }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
double dot(Vec3 a, Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
double length(Vec3 a) { return std::hypot(a.x,a.y,a.z); }
bool finite(Vec3 a) {
  return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}
double angle(Vec3 a, Vec3 b) {
  const double la=length(a), lb=length(b);
  if (!(la>1e-6) || !(lb>1e-6) || !std::isfinite(la) ||
      !std::isfinite(lb)) return std::numeric_limits<double>::infinity();
  // Match Echo.math.normalize: scale each component before taking the dot.
  const Vec3 na={a.x/la,a.y/la,a.z/la};
  const Vec3 nb={b.x/lb,b.y/lb,b.z/lb};
  const double cosine=std::clamp(dot(na,nb),-1.0,1.0);
  return std::acos(cosine)*180.0/3.14159265358979323846;
}
}

// camera: position/right/up/forward[12], center[2], tan-half-FOV[2],
// render size[2]. Each row: entity position[3], Aim point[3]. Each output:
// entity distance, angular score, screen error in physical pixels.
extern "C" __declspec(dllexport) int echo_runtime_target_metrics(
    const double *camera, const double *rows, unsigned int count,
    double *output) {
  if (!camera || !rows || !output || count>4096) return 0;
  for (int i=0; i<18; ++i)
    if (!std::isfinite(camera[i])) return 0;
  const Vec3 position=read(camera), right=read(camera+3),
      up=read(camera+6), forward=read(camera+9);
  if (!finite(position) || !finite(right) || !finite(up) ||
      !finite(forward) || camera[12]<=0.0 || camera[13]<=0.0 ||
      camera[14]<=0.0 || camera[15]<=0.0 || camera[16]<=0.0 ||
      camera[17]<=0.0) return 0;
  for (unsigned int i=0; i<count; ++i) {
    const double *row=rows+i*6;
    for (int j=0; j<6; ++j)
      if (!std::isfinite(row[j])) return 0;
    const Vec3 entity=read(row), point=read(row+3);
    const Vec3 entity_delta=sub(entity,position), delta=sub(point,position);
    output[i*3]=length(entity_delta);
    output[i*3+1]=angle(forward,delta);
    const double z=dot(delta,forward);
    double pixels=std::numeric_limits<double>::infinity();
    if (std::isfinite(z) && z>0.01) {
      const double sx=camera[12]*(1.0+dot(delta,right)/(z*camera[14]));
      const double sy=camera[13]*(1.0-dot(delta,up)/(z*camera[15]));
      if (std::isfinite(sx) && std::isfinite(sy))
        pixels=std::hypot((sx-camera[12])*camera[16]/(camera[12]*2.0),
                          (sy-camera[13])*camera[17]/(camera[13]*2.0));
    }
    output[i*3+2]=pixels;
  }
  return 1;
}

// Batch the agent's worldToScreen calls for entity/vehicle state. The fifth
// output field distinguishes a point behind the camera from a valid point
// outside the viewport; both cases are significant to ESP policy.
extern "C" __declspec(dllexport) int echo_runtime_project_points(
    const double *camera, const double *points, unsigned int count,
    double *output) {
  if (!camera || !points || !output || count>4096) return 0;
  for (int i=0; i<16; ++i)
    if (!std::isfinite(camera[i])) return 0;
  if (camera[14]<=0.0 || camera[15]<=0.0) return 0;
  const Vec3 position=read(camera), right=read(camera+3),
      up=read(camera+6), forward=read(camera+9);
  for (unsigned int i=0; i<count; ++i) {
    const Vec3 point=read(points+i*3);
    double *row=output+i*5;
    row[0]=row[1]=row[2]=row[3]=row[4]=0.0;
    if (!finite(point)) continue;
    const Vec3 delta=sub(point,position);
    const double z=dot(delta,forward);
    if (!std::isfinite(z) || z<=0.01) continue;
    const double x=camera[12]*(1.0+dot(delta,right)/(z*camera[14]));
    const double y=camera[13]*(1.0-dot(delta,up)/(z*camera[15]));
    if (!std::isfinite(x) || !std::isfinite(y)) continue;
    row[0]=x; row[1]=y; row[2]=z;
    row[3]=(x>=0.0 && y>=0.0 && x<=camera[12]*2.0 &&
            y<=camera[13]*2.0) ? 1.0 : 0.0;
    row[4]=1.0;
  }
  return 1;
}
