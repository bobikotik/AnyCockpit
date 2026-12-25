// Dresses the hand model of SteamVR: cuts its surface along the borders of the zones, paints them and lifts plates off it.
#pragma once

#include "core/gloves.h"
#include "render/model.h"

namespace anycockpit {

HandMesh dress(const HandMesh& bare, const Glove& glove);

}  // namespace anycockpit
