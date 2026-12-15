#ifndef METEORSHIP_AUDIOMANAGER_H
#define METEORSHIP_AUDIOMANAGER_H

// Sound effects. Every .wav, .ogg and .flac under assets/sounds is loaded at startup
// and played by its file name without the extension ("explosion" for explosion.wav).
// A small pool of voices is reused, so a burst of shots never runs out of sounds.

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>

namespace ms::engine::audio {
    class AudioManager {
        std::size_t maxVoices;

        std::unordered_map<std::string, sf::SoundBuffer> buffers;
        std::vector<sf::Sound> voices;
        std::size_t nextVoice = 0;
        float masterVolume = 0.8f; // 0..1
        std::mt19937 random{std::random_device{}()};

    public:
        // At most `maxVoices` sounds play at once; the oldest makes room. Room for every voice
        // is made up front: a playing sf::Sound must never be moved.
        explicit AudioManager(const std::size_t maxVoices = 16) : maxVoices(std::max<std::size_t>(maxVoices, 1)) {
            voices.reserve(this->maxVoices);
        }
        AudioManager(const AudioManager&) = delete;
        AudioManager& operator=(const AudioManager&) = delete;

        // loads every sound file in the folder (and its subfolders); bad files are logged
        void loadSounds(const std::filesystem::path& folder);

        // Plays a loaded sound. volume is 0..1 on top of the master volume; pitchJitter
        // varies the pitch randomly by up to that fraction, so repeats sound less samey.
        // Unknown names are logged once and ignored.
        void play(std::string_view name, float volume = 1.f, float pitchJitter = 0.05f);

        void setMasterVolume(float volume);
        [[nodiscard]] float getMasterVolume() const { return masterVolume; }
        [[nodiscard]] bool has(std::string_view name) const { return buffers.contains(std::string(name)); }

        // stops every voice; call before the buffers go away
        void stopAll();
        ~AudioManager() { stopAll(); }
    };
}

#endif //METEORSHIP_AUDIOMANAGER_H
