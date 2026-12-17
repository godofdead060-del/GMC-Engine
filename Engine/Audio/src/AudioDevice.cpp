#include "gmc/audio/AudioDevice.hpp"
#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#if defined(__ANDROID__)
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#elif defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

namespace gmc::audio {
namespace {
constexpr std::size_t kFramesPerBuffer=512;
constexpr std::uint32_t kDeviceRate=44100;
}

struct AudioDevice::Impl {
    explicit Impl(AudioDevice* value):owner(value){}
    AudioDevice* owner{};
    std::atomic<bool> running{false};
    std::array<std::vector<float>,2> mixBuffers;
    std::array<std::vector<std::int16_t>,2> outputBuffers;
    unsigned int nextBuffer{0};

    void PrepareBuffers() {
        for(std::size_t i=0;i<2;++i){
            mixBuffers[i].resize(kFramesPerBuffer*2);
            outputBuffers[i].resize(kFramesPerBuffer*2);
        }
    }
    void Fill(unsigned int index) {
        if(!running||!owner)return;
        std::lock_guard lock(owner->mutex_);
        owner->mixer_.Mix(mixBuffers[index].data(),kFramesPerBuffer);
        for(std::size_t i=0;i<outputBuffers[index].size();++i){
            const float sample=std::clamp(mixBuffers[index][i],-1.0f,1.0f);
            outputBuffers[index][i]=static_cast<std::int16_t>(std::lrint(sample*32767.0f));
        }
    }

#if defined(__ANDROID__)
    SLObjectItf engineObject{};
    SLEngineItf engine{};
    SLObjectItf outputMixObject{};
    SLObjectItf playerObject{};
    SLPlayItf play{};
    SLAndroidSimpleBufferQueueItf queue{};

    static void QueueCallback(SLAndroidSimpleBufferQueueItf,void* context) {
        auto* self=static_cast<Impl*>(context);
        if(!self||!self->running||!self->queue)return;
        const unsigned int index=self->nextBuffer++%2u;
        self->Fill(index);
        (*self->queue)->Enqueue(self->queue,self->outputBuffers[index].data(),
            static_cast<SLuint32>(self->outputBuffers[index].size()*sizeof(std::int16_t)));
    }

    bool Start() {
        PrepareBuffers();
        if(slCreateEngine(&engineObject,0,nullptr,0,nullptr,nullptr)!=SL_RESULT_SUCCESS)return false;
        if((*engineObject)->Realize(engineObject,SL_BOOLEAN_FALSE)!=SL_RESULT_SUCCESS)return false;
        if((*engineObject)->GetInterface(engineObject,SL_IID_ENGINE,&engine)!=SL_RESULT_SUCCESS)return false;
        if((*engine)->CreateOutputMix(engine,&outputMixObject,0,nullptr,nullptr)!=SL_RESULT_SUCCESS)return false;
        if((*outputMixObject)->Realize(outputMixObject,SL_BOOLEAN_FALSE)!=SL_RESULT_SUCCESS)return false;
        SLDataLocator_AndroidSimpleBufferQueue locator{SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE,2};
        SLDataFormat_PCM format{SL_DATAFORMAT_PCM,2,SL_SAMPLINGRATE_44_1,
            SL_PCMSAMPLEFORMAT_FIXED_16,SL_PCMSAMPLEFORMAT_FIXED_16,
            (SL_SPEAKER_FRONT_LEFT|SL_SPEAKER_FRONT_RIGHT),SL_BYTEORDER_LITTLEENDIAN};
        SLDataSource audioSource{&locator,&format};
        SLDataLocator_OutputMix outputLocator{SL_DATALOCATOR_OUTPUTMIX,outputMixObject};
        SLDataSink audioSink{&outputLocator,nullptr};
        const SLInterfaceID ids[]={SL_IID_ANDROIDSIMPLEBUFFERQUEUE};
        const SLboolean required[]={SL_BOOLEAN_TRUE};
        if((*engine)->CreateAudioPlayer(engine,&playerObject,&audioSource,&audioSink,1,ids,required)!=SL_RESULT_SUCCESS)return false;
        if((*playerObject)->Realize(playerObject,SL_BOOLEAN_FALSE)!=SL_RESULT_SUCCESS)return false;
        if((*playerObject)->GetInterface(playerObject,SL_IID_PLAY,&play)!=SL_RESULT_SUCCESS)return false;
        if((*playerObject)->GetInterface(playerObject,SL_IID_ANDROIDSIMPLEBUFFERQUEUE,&queue)!=SL_RESULT_SUCCESS)return false;
        if((*queue)->RegisterCallback(queue,QueueCallback,this)!=SL_RESULT_SUCCESS)return false;
        owner->mixer_.SetOutputRate(kDeviceRate);
        running=true;nextBuffer=0;
        for(unsigned int i=0;i<2;++i){
            Fill(i);
            if((*queue)->Enqueue(queue,outputBuffers[i].data(),
                static_cast<SLuint32>(outputBuffers[i].size()*sizeof(std::int16_t)))!=SL_RESULT_SUCCESS){running=false;return false;}
        }
        nextBuffer=0;
        return (*play)->SetPlayState(play,SL_PLAYSTATE_PLAYING)==SL_RESULT_SUCCESS;
    }

    void Stop() noexcept {
        running=false;
        if(play)(*play)->SetPlayState(play,SL_PLAYSTATE_STOPPED);
        if(queue)(*queue)->Clear(queue);
        if(playerObject)(*playerObject)->Destroy(playerObject);
        if(outputMixObject)(*outputMixObject)->Destroy(outputMixObject);
        if(engineObject)(*engineObject)->Destroy(engineObject);
        engineObject=nullptr;engine=nullptr;outputMixObject=nullptr;playerObject=nullptr;play=nullptr;queue=nullptr;
    }
#elif defined(_WIN32)
    HWAVEOUT wave{};
    std::array<WAVEHDR,2> headers{};

    static void CALLBACK WaveCallback(HWAVEOUT,UINT message,DWORD_PTR instance,DWORD_PTR param1,DWORD_PTR) {
        if(message!=WOM_DONE)return;
        auto* self=reinterpret_cast<Impl*>(instance);
        auto* header=reinterpret_cast<WAVEHDR*>(param1);
        if(!self||!self->running||!header)return;
        const unsigned int index=header==&self->headers[0]?0u:1u;
        self->Fill(index);
        header->dwBufferLength=static_cast<DWORD>(self->outputBuffers[index].size()*sizeof(std::int16_t));
        waveOutWrite(self->wave,header,sizeof(WAVEHDR));
    }

    bool Start() {
        PrepareBuffers();
        WAVEFORMATEX format{};
        format.wFormatTag=WAVE_FORMAT_PCM;format.nChannels=2;format.nSamplesPerSec=kDeviceRate;
        format.wBitsPerSample=16;format.nBlockAlign=4;format.nAvgBytesPerSec=kDeviceRate*4;
        if(waveOutOpen(&wave,WAVE_MAPPER,&format,reinterpret_cast<DWORD_PTR>(WaveCallback),
                       reinterpret_cast<DWORD_PTR>(this),CALLBACK_FUNCTION)!=MMSYSERR_NOERROR)return false;
        owner->mixer_.SetOutputRate(kDeviceRate);
        running=true;
        for(unsigned int i=0;i<2;++i){
            auto& header=headers[i];header={};header.lpData=reinterpret_cast<LPSTR>(outputBuffers[i].data());
            header.dwBufferLength=static_cast<DWORD>(outputBuffers[i].size()*sizeof(std::int16_t));
            if(waveOutPrepareHeader(wave,&header,sizeof(WAVEHDR))!=MMSYSERR_NOERROR){Stop();return false;}
            Fill(i);
            if(waveOutWrite(wave,&header,sizeof(WAVEHDR))!=MMSYSERR_NOERROR){Stop();return false;}
        }
        return true;
    }

    void Stop() noexcept {
        running=false;
        if(wave){waveOutReset(wave);for(auto& header:headers)if(header.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(wave,&header,sizeof(WAVEHDR));waveOutClose(wave);wave=nullptr;}
        headers={};
    }
#else
    bool Start() { return false; }
    void Stop() noexcept { running=false; }
#endif
};

AudioDevice::AudioDevice():impl_(std::make_unique<Impl>(this)){}
AudioDevice::~AudioDevice(){Stop();}

bool AudioDevice::Start() {
    if(IsRunning())return true;
    if(!impl_)return false;
    if(impl_->Start())return true;
    impl_->Stop();
    return false;
}
void AudioDevice::Stop() noexcept {if(impl_)impl_->Stop();}
bool AudioDevice::IsRunning() const noexcept {return impl_&&impl_->running;}

VoiceHandle AudioDevice::Play(std::shared_ptr<const AudioClip> clip,float volume,float pan,bool loop) {
    std::lock_guard lock(mutex_);return mixer_.Play(std::move(clip),volume,pan,loop);
}
bool AudioDevice::StopVoice(VoiceHandle voice) noexcept {std::lock_guard lock(mutex_);return mixer_.Stop(voice);}
bool AudioDevice::SetVolume(VoiceHandle voice,float volume) noexcept {std::lock_guard lock(mutex_);return mixer_.SetVolume(voice,volume);}
bool AudioDevice::SetPan(VoiceHandle voice,float pan) noexcept {std::lock_guard lock(mutex_);return mixer_.SetPan(voice,pan);}
bool AudioDevice::SetPitch(VoiceHandle voice,float pitch) noexcept {std::lock_guard lock(mutex_);return mixer_.SetPitch(voice,pitch);}
bool AudioDevice::SetLooping(VoiceHandle voice,bool loop) noexcept {std::lock_guard lock(mutex_);return mixer_.SetLooping(voice,loop);}
bool AudioDevice::Pause(VoiceHandle voice) noexcept {std::lock_guard lock(mutex_);return mixer_.Pause(voice);}
bool AudioDevice::Resume(VoiceHandle voice) noexcept {std::lock_guard lock(mutex_);return mixer_.Resume(voice);}

} // namespace gmc::audio
