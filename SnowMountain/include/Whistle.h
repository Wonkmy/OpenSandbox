#pragma once
#include <cstdint>

namespace snow::net { class RoomClient; }
struct ClimbSession;

void LoadWhistles();
void SilenceWhistles();
void UnloadWhistles();
int WhistleSecondsLeft();
void UpdateWhistles(snow::net::RoomClient& client,const ClimbSession& play);
float WhistleGesture(std::uint32_t id,std::uint8_t slot);
bool DrawWhistleHint(float x,float y,float width,bool showHint);
