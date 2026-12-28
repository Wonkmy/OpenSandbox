#pragma once
#include "MountainUI.h"

struct ClimbSession;

bool DrawMenuFrame(int& choice);
ClimbAction DrawClimbFrame(ClimbSession& play,float dt,bool readyToShoot);
