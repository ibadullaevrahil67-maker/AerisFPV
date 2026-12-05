#pragma once
#include "snapshot.h"
#include <algorithm>

namespace aeris::external {
inline bool menu_session_present(const GameSnapshot& s){
    if(!s.valid||s.replay||!s.process_generation||!s.world_generation||!s.local_player)return false;
    return std::any_of(s.entities.begin(),s.entities.end(),[&](const auto& e){return e.id==*s.local_player&&e.is_local&&e.valid&&e.alive&&e.point_valid;});
}
// Arma's animated main menu also has a World and Camera. Admission requires
// the provider's qualified RealPlayer owner; remote actors cannot replace it.
inline bool gameplay_session_active(const GameSnapshot& s,TimePoint now) {
    const auto context=s.context_checked_at==TimePoint{}?s.timestamp:s.context_checked_at;
    if(!s.valid||s.replay||!s.process_generation||!s.world_generation||!s.camera.valid||
       !s.local_player||!*s.local_player||!fresh(context,now,std::chrono::milliseconds(50)))return false;
    return std::any_of(s.entities.begin(),s.entities.end(),[&](const auto& e){
        return e.id==*s.local_player&&e.is_local&&e.valid&&e.alive&&e.point_valid&&
            fresh(e.fast_at,now,std::chrono::milliseconds(50));
    });
}
}
