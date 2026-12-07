#ifndef COMMON_PHYSICS_HPP
#define COMMON_PHYSICS_HPP

#include<vector>
#include "point.hpp"
#include "vector.hpp"
#include "constants.hpp"
#include "enclosure.hpp"
#include <cmath>
namespace common {
struct force_2d{
  double fx;
  double fy;
};
[[nodiscard]] inline force_2d pair_force(double dx, double dy, double m1,  double m2) noexcept{
  double const dist_sq=(dx*dx)+(dy*dy);
  double const ep_sq=common::constants::EPSILON*common::constants::EPSILON;
  bool const safe=(dist_sq>=ep_sq);
  double const safe_dist= safe ? dist_sq : 1.0;
  double const onebydist=1.0 / (safe_dist * std::sqrt(safe_dist));
double const scalar = safe ? (common::constants::G * (m1 * m2) * onebydist) : 0.0;
  return force_2d{dx * scalar, dy * scalar};




}
inline void kick_drift(double & pos, double & vel, double accel, double dt) noexcept{
  vel+=accel*dt;
  pos+=vel*dt;
}
inline void rebound_axis(double &pos, double &vel, double radius ,double limit) noexcept{
  if (pos-radius<=0.0){
    pos=radius;
  
  if (vel<0.0){
    vel=vel*(-1);}
}
  if (pos+radius>=limit){
    pos=limit-radius;
    if (vel>0.0){
    
    vel=vel*(-1);}
  }
}





[[nodiscard]] inline vec2d compute_force(point const & p1, double m1, point const & p2, double m2) {
  auto const force= pair_force(p2.getx()-p1.getx(),p2.gety()-p1.gety(),m1,m2);
  return {force.fx, force.fy};
}
inline void update_kinematics(point & pos, vec2d & vel, vec2d const & accel, double dt) {
  double x= pos.getx();
  double y=pos.gety();
  double velx=vel.getx();
  double vely=vel.gety();
  kick_drift(x,velx,accel.getx(),dt);
  kick_drift(y,vely,accel.gety(),dt);
  pos.setx(x);
  pos.sety(y);
  vel.setx(velx);
  vel.sety(vely);

}


/**
 * @brief Applies wall collision rebounds (left, right, bottom, top boundaries).
 * @details Checks <= / >= boundary limits, clamps position inside [r, limit - r],
 *          and reverses velocity direction if moving toward the wall.
 */
inline void apply_rebound(point & pos, vec2d & vel, double radius, enclosure box) {

double x = pos.getx();
  double y = pos.gety();
  double vx = vel.getx();
  double vy = vel.gety();

  rebound_axis(x, vx, radius, box.width);
  rebound_axis(y, vy, radius, box.height);

  pos.setx(x);
  pos.sety(y);
  vel.setx(vx);
  vel.sety(vy);}



}
#endif