#ifndef METEORSHIP_RUNEVENTS_H
#define METEORSHIP_RUNEVENTS_H

namespace ms::run {
    // a wave began (the first is 1); WaveSpawner raises it
    struct WaveStarted {
        int wave;
    };
}

#endif //METEORSHIP_RUNEVENTS_H
