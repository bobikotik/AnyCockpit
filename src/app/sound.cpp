#include "app/sound.h"

#include <windows.h>

#include <wrl/client.h>
#include <xaudio2.h>

#include "platform/log.h"
#include "core/click.h"

namespace anycockpit {

struct Sound::Impl {
    Microsoft::WRL::ComPtr<IXAudio2> engine;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* voices[8] = {};
    std::map<std::pair<float, int>, std::vector<float>> clicks;  // stereo, by tone and hand; must outlive the playback
    float volume = 0;

    ~Impl() {
        if (engine) engine->StopEngine();
        for (auto* v : voices)
            if (v) v->DestroyVoice();
        if (master) master->DestroyVoice();
    }
    HRESULT open() {
        HRESULT r = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(r) && r != RPC_E_CHANGED_MODE) return r;
        if (FAILED(r = XAudio2Create(&engine))) return r;
        if (FAILED(r = engine->CreateMasteringVoice(&master))) return r;
        WAVEFORMATEX format{WAVE_FORMAT_IEEE_FLOAT, 2, kSampleRate, kSampleRate * 8, 8, 32, 0};
        for (auto*& v : voices) {
            if (FAILED(r = engine->CreateSourceVoice(&v, &format))) return r;
            v->Start();
        }
        return S_OK;
    }
};

Sound::Sound(float volume) { set_volume(volume); }

void Sound::set_volume(float volume) {
    if (impl_) impl_->volume = volume;
    if (impl_ || volume <= 0 || failed_) return;
    impl_ = std::make_unique<Impl>();
    impl_->volume = volume;
    if (const HRESULT r = impl_->open(); FAILED(r)) {
        logf("Sound: no audio output (0x%08lX), clicks are silent", static_cast<unsigned long>(r));
        impl_.reset();
        failed_ = true;
    }
}

Sound::~Sound() = default;

void Sound::play(int hand, const Haptic& event) {
    if (!impl_ || impl_->volume <= 0 || event.tone <= 0) return;
    auto& samples = impl_->clicks[{event.tone, hand}];
    if (samples.empty())
        for (const float s : click_samples(event.tone)) {
            samples.push_back(s * (hand == 0 ? 0.9f : 0.5f));
            samples.push_back(s * (hand == 0 ? 0.5f : 0.9f));
        }
    for (auto* v : impl_->voices) {
        XAUDIO2_VOICE_STATE state{};
        v->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (state.BuffersQueued > 0) continue;
        XAUDIO2_BUFFER buffer{};
        buffer.Flags = XAUDIO2_END_OF_STREAM;
        buffer.AudioBytes = static_cast<UINT32>(samples.size() * sizeof(float));
        buffer.pAudioData = reinterpret_cast<const BYTE*>(samples.data());
        v->SetVolume(impl_->volume * event.strength);
        v->SubmitSourceBuffer(&buffer);
        return;
    }
}

}  // namespace anycockpit
