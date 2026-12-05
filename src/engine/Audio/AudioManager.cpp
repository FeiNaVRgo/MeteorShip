#include "engine/Audio/AudioManager.h"

#include <algorithm>
#include <cctype>
#include <system_error>

#include "engine/Utility/Log.h"
#include "engine/Scripting/LuaCall.h"

namespace ms::engine::audio {
    void AudioManager::loadSounds(const std::filesystem::path& folder) {
        std::error_code error;
        if (!std::filesystem::is_directory(folder, error)) {
            logging::warn("No sound folder at {}; the game is silent", folder.string());
            return;
        }
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, error)) {
            if (!entry.is_regular_file()) continue;
            auto extension = entry.path().extension().string();
            std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return std::tolower(c); });
            if (extension != ".wav" && extension != ".ogg" && extension != ".flac") continue;
            sf::SoundBuffer buffer;
            if (!buffer.loadFromFile(entry.path())) {
                logging::error("Could not load sound {}", entry.path().string());
                continue;
            }
            buffers.insert_or_assign(entry.path().stem().string(), std::move(buffer));
        }
        logging::info("Loaded {} sound(s)", buffers.size());
    }

    void AudioManager::play(const std::string_view name, const float volume, const float pitchJitter) {
        if (masterVolume <= 0.f || volume <= 0.f) return;
        const auto buffer = buffers.find(std::string(name));
        if (buffer == buffers.end()) {
            if (logging::once("sound " + std::string(name))) {
                logging::warn("Unknown sound '{}' (looked in assets/sounds)", name);
            }
            return;
        }

        // a free voice if there is one, otherwise a new one, otherwise the oldest
        sf::Sound* voice = nullptr;
        for (auto& candidate : voices) {
            if (candidate.getStatus() == sf::Sound::Status::Stopped) {
                voice = &candidate;
                break;
            }
        }
        if (!voice && voices.size() < MaxVoices) {
            voice = &voices.emplace_back(buffer->second);
        }
        if (!voice) {
            voice = &voices[nextVoice];
            nextVoice = (nextVoice + 1) % voices.size();
            voice->stop();
        }

        voice->setBuffer(buffer->second);
        voice->setVolume(std::clamp(masterVolume * volume, 0.f, 1.f) * 100.f);
        std::uniform_real_distribution<float> jitter(-pitchJitter, pitchJitter);
        voice->setPitch(1.f + (pitchJitter > 0.f ? jitter(random) : 0.f));
        voice->play();
    }

    void AudioManager::setMasterVolume(const float volume) {
        masterVolume = std::clamp(volume, 0.f, 1.f);
    }

    void AudioManager::stopAll() {
        for (auto& voice : voices) voice.stop();
    }
}
