#pragma once

#include "channel.h"

#include <functional>
#include <map>
#include <stdexcept>

using Business = StateUpdate (*)(const EvaluateInput&);
