#ifndef METEORSHIP_RUNEVENTS_H
#define METEORSHIP_RUNEVENTS_H

#include "engine/Events/EventMark.h"

namespace ms::run {
    // a wave began (the first is 1); WaveSpawner raises it
    struct MS_EVENT WaveStarted {
        int wave;
    };
}

#endif //METEORSHIP_RUNEVENTS_H
