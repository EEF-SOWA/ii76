#ifndef GAIN_PROCESSOR_HPP
#define GAIN_PROCESSOR_HPP

#include <cstddef>
#include <cmath>
#include <atomic>

// Plugin 클래스(메시지 스레드)에서 setGainDb()를 호출하고,
// 오디오 스레드에서만 prepare()/process()를 호출한다는 전제로 설계됨.
// prepare()와 process()가 서로 다른 스레드에서 동시에 불릴 가능성이 있다면
// currentGainLinear도 atomic으로 바꾸거나 별도 락프리 핸드오프가 필요하다.
class StereoGainProcessor {
public:
    StereoGainProcessor() noexcept
        : sampleRate(44100.0), targetGainDb(0.0f), currentGainLinear(1.0f) {}

    void prepare(double newSampleRate) noexcept {
        sampleRate = newSampleRate;
        const float targetDb = targetGainDb.load(std::memory_order_relaxed);
        currentGainLinear = std::pow(10.0f, targetDb / 20.0f);
    }

    void setGainDb(float gainDb) noexcept {
        targetGainDb.store(gainDb, std::memory_order_relaxed);
    }

    // 버퍼 샘플 타입에 대해 템플릿화: iPlug2의 `sample`은 빌드 설정에 따라
    // float 또는 double이므로, reinterpret_cast로 타입을 속이지 않고
    // 호출 측 타입 그대로 받아 곱셈 시점에만 float 게인을 캐스팅한다.
    template <typename SampleType>
    void process(SampleType** buffer, size_t numChannels, size_t numSamples) noexcept {
        const float targetDb = targetGainDb.load(std::memory_order_relaxed);
        const float targetGainLinear = std::pow(10.0f, targetDb / 20.0f);

        // 스무딩 계수 산출 (인간의 청각 반응에 맞춘 20ms 반응 시간 설정)
        const float smoothingTimeSec = 0.020f;
        const float alpha = 1.0f - std::exp(-1.0f / (static_cast<float>(sampleRate) * smoothingTimeSec));

        for (size_t i = 0; i < numSamples; ++i) {
            // 샘플 단위 쇄도 보정으로 지퍼 노이즈 제거
            currentGainLinear += alpha * (targetGainLinear - currentGainLinear);

            for (size_t channel = 0; channel < numChannels; ++channel) {
                buffer[channel][i] *= static_cast<SampleType>(currentGainLinear);
            }
        }
    }

private:
    double sampleRate;
    std::atomic<float> targetGainDb;
    float currentGainLinear;
};

#endif // GAIN_PROCESSOR_HPP
