#pragma once
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

class NoiseRemoverDSP
{
public:
    static constexpr int fftOrder = 11; // 2048 muestras
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int numBins = fftSize / 2 + 1;
    static constexpr int hopSize = fftSize / 4; // 512 muestras (75% solapamiento)

    NoiseRemoverDSP()
        : forwardFFT(fftOrder),
          window(fftSize, juce::dsp::WindowingFunction<float>::hann)
    {
    }

    void prepare(double sampleRate, int samplesPerBlock, int numChannels)
    {
        sr = sampleRate;
        channels = std::max(1, numChannels);

        juce::dsp::ProcessSpec spec{ sampleRate, static_cast<juce::uint32>(samplesPerBlock), static_cast<juce::uint32>(channels) };
        hpf.prepare(spec);
        vocalFocusEq.prepare(spec);

        channelStates.resize(channels);
        for (auto& st : channelStates)
        {
            st.reset();
        }

        // Precalcular ventana normalizada para COLA (Constant Overlap-Add)
        colaNorm.assign(fftSize, 0.0f);
        std::vector<float> win(fftSize, 0.0f);
        window.fillWindowingTables(win.data(), fftSize, juce::dsp::WindowingFunction<float>::hann, false);
        for (int pos = 0; pos < fftSize; pos += hopSize)
        {
            for (int i = 0; i < fftSize; ++i)
            {
                int idx = (pos + i) % fftSize;
                if (i < fftSize)
                    colaNorm[i] += win[i] * win[i];
            }
        }
        // Normalizacion simplificada para ventana Hann con 4x overlap
        colaScale = 1.5f;

        noiseFloorDb = -65.0f;
        currentReductionDb = 0.0f;
        updateEq(85.0f, 0.0f);
    }

    void updateEq(float hpfFreq, float vocalPresenceDb)
    {
        if (sr <= 0.0) return;
        *hpf.state = *juce::dsp::IIR::Coefficients<float>::makeHighPass(
            sr, juce::jlimit(20.0f, 220.0f, hpfFreq), 0.72f);
        *vocalFocusEq.state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            sr, 2600.0f, 0.9f, juce::Decibels::decibelsToGain(vocalPresenceDb));
    }

    void captureNoiseProfile()
    {
        captureRequested.store(true);
    }

    void clearNoiseProfile()
    {
        clearRequested.store(true);
    }

    void process(juce::AudioBuffer<float>& buffer,
                 float hpfFreq,
                 float reductionPct,
                 float floorDb,
                 float smoothingPct,
                 float voiceProtectPct,
                 float vocalPresenceDb,
                 float mixPct,
                 float outGainDb)
    {
        updateEq(hpfFreq, vocalPresenceDb);

        const int numChannels = buffer.getNumChannels();
        const int numSamples = buffer.getNumSamples();
        const float redAmt = juce::jlimit(0.0f, 1.0f, reductionPct * 0.01f);
        const float smoothAmt = juce::jlimit(0.0f, 1.0f, smoothingPct * 0.01f);
        const float protectAmt = juce::jlimit(0.0f, 1.0f, voiceProtectPct * 0.01f);
        const float wetMix = juce::jlimit(0.0f, 1.0f, mixPct * 0.01f);
        const float floorGain = juce::Decibels::decibelsToGain(floorDb);
        const float outGain = juce::Decibels::decibelsToGain(outGainDb);

        // Guardar copia seca para mezcla paralela / preservacion
        dryBuffer.setSize(numChannels, numSamples, false, false, true);
        for (int ch = 0; ch < numChannels; ++ch)
            dryBuffer.copyFrom(ch, 0, buffer, ch, 0, numSamples);

        // 1. Corte de subgraves/retumbo antes del analisis espectral
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> ctx(block);
        hpf.process(ctx);

        const bool doCapture = captureRequested.exchange(false);
        const bool doClear = clearRequested.exchange(false);

        float frameReductionSum = 0.0f;
        int frameCount = 0;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& st = channelStates[ch % static_cast<int>(channelStates.size())];
            if (doClear)
                st.clearProfile();

            float* data = buffer.getWritePointer(ch);

            for (int i = 0; i < numSamples; ++i)
            {
                const float inSample = data[i];
                st.inputFifo[st.fifoWritePos] = inSample;
                st.fifoWritePos = (st.fifoWritePos + 1) % fftSize;
                st.samplesSinceHop++;

                if (st.samplesSinceHop >= hopSize)
                {
                    st.samplesSinceHop = 0;
                    processSpectralFrame(st, redAmt, floorGain, smoothAmt, protectAmt, doCapture, frameReductionSum, frameCount);
                }

                const float wetSample = st.outputAccum[st.accumReadPos] * colaScale;
                st.outputAccum[st.accumReadPos] = 0.0f;
                st.accumReadPos = (st.accumReadPos + 1) % fftSize;

                const float drySample = dryBuffer.getSample(ch, i);
                data[i] = drySample * (1.0f - wetMix) + wetSample * wetMix;
            }
        }

        // 2. Presencia vocal suave post-limpieza y ganancia de salida
        vocalFocusEq.process(ctx);
        buffer.applyGain(outGain);

        if (frameCount > 0)
        {
            const float avgRed = frameReductionSum / static_cast<float>(frameCount);
            currentReductionDb = currentReductionDb * 0.75f + avgRed * 0.25f;
        }
    }

    float getReductionDb() const noexcept { return currentReductionDb; }
    bool hasProfile() const noexcept
    {
        if (channelStates.empty()) return false;
        return channelStates[0].profileFrames > 0;
    }

private:
    struct ChannelState
    {
        std::array<float, fftSize> inputFifo{};
        std::array<float, fftSize * 2> fftData{};
        std::array<float, fftSize> outputAccum{};
        std::array<float, numBins> noiseMag{};
        std::array<float, numBins> prevGain{};
        std::array<float, numBins> smoothedMag{};

        int fifoWritePos = 0;
        int accumReadPos = 0;
        int samplesSinceHop = 0;
        int profileFrames = 0;

        void reset()
        {
            inputFifo.fill(0.0f);
            fftData.fill(0.0f);
            outputAccum.fill(0.0f);
            smoothedMag.fill(0.0f);
            prevGain.fill(1.0f);
            fifoWritePos = 0;
            accumReadPos = 0;
            samplesSinceHop = 0;
            clearProfile();
        }

        void clearProfile()
        {
            noiseMag.fill(1e-6f);
            profileFrames = 0;
        }
    };

    void processSpectralFrame(ChannelState& st,
                              float redAmt,
                              float floorGain,
                              float smoothAmt,
                              float protectAmt,
                              bool captureNoise,
                              float& frameReductionSum,
                              int& frameCount)
    {
        // Copiar FIFO circular en orden lineal
        for (int i = 0; i < fftSize; ++i)
        {
            int idx = (st.fifoWritePos + i) % fftSize;
            st.fftData[i] = st.inputFifo[idx];
        }
        std::fill(st.fftData.begin() + fftSize, st.fftData.end(), 0.0f);

        // Aplicar ventana Hann
        window.multiplyWithWindowingTable(st.fftData.data(), fftSize);

        // FFT directa
        forwardFFT.performRealOnlyForwardTransform(st.fftData.data(), true);

        // Calcular energía vocal media (180 Hz - 3800 Hz) para proteger transientes de voz
        const float binHz = static_cast<float>(sr) / static_cast<float>(fftSize);
        float vocalEnergy = 0.0f;
        int vocalBins = 0;
        for (int b = 1; b < numBins; ++b)
        {
            float hz = b * binHz;
            float re = st.fftData[2 * b];
            float im = st.fftData[2 * b + 1];
            float mag = std::sqrt(re * re + im * im) + 1e-9f;

            if (hz >= 180.0f && hz <= 3800.0f)
            {
                vocalEnergy += mag;
                vocalBins++;
            }
        }
        const float avgVocalMag = vocalBins > 0 ? (vocalEnergy / static_cast<float>(vocalBins)) : 1e-6f;
        const bool isVoiceActive = avgVocalMag > 0.018f;

        // Aprendizaje o actualizacion adaptativa del perfil de ruido
        for (int b = 0; b < numBins; ++b)
        {
            float re = st.fftData[2 * b];
            float im = st.fftData[2 * b + 1];
            float mag = std::sqrt(re * re + im * im) + 1e-9f;

            // Suavizado temporal de magnitud para evitar musical noise
            const float magSmooth = juce::jmap(smoothAmt, 0.0f, 1.0f, 0.15f, 0.78f);
            st.smoothedMag[b] = st.smoothedMag[b] * magSmooth + mag * (1.0f - magSmooth);

            if (captureNoise)
            {
                const float alpha = st.profileFrames == 0 ? 1.0f : 0.25f;
                st.noiseMag[b] = st.noiseMag[b] * (1.0f - alpha) + mag * alpha;
            }
            else if (!isVoiceActive)
            {
                // Aprendizaje silencioso en pausas de voz
                const float adapt = st.profileFrames < 10 ? 0.20f : 0.015f;
                st.noiseMag[b] = std::min(st.noiseMag[b] * (1.0f - adapt) + mag * adapt,
                                          st.noiseMag[b] * 1.15f + 1e-7f);
            }
        }

        if (captureNoise)
            st.profileFrames++;
        else if (!isVoiceActive && st.profileFrames < 64)
            st.profileFrames++;

        // Sustracción espectral quirúrgica con máscara de protección vocal
        float avgGain = 1.0f;
        for (int b = 0; b < numBins; ++b)
        {
            float hz = b * binHz;
            float re = st.fftData[2 * b];
            float im = st.fftData[2 * b + 1];
            float mag = std::sqrt(re * re + im * im) + 1e-9f;

            float noiseRef = st.noiseMag[b];
            // Factor de sobre-sustracción más fuerte fuera de la voz y moderado en formantes
            float overSub = 1.0f + redAmt * 2.4f;
            if (isVoiceActive && hz >= 220.0f && hz <= 4200.0f)
                overSub *= (1.0f - protectAmt * 0.45f);

            float cleanMag = std::max(0.0f, st.smoothedMag[b] - overSub * noiseRef);
            float targetGain = cleanMag / std::max(st.smoothedMag[b], 1e-9f);

            // Piso espectral para evitar huecos artificiales
            float binFloor = isVoiceActive ? std::max(floorGain, 0.12f) : floorGain;
            targetGain = juce::jlimit(binFloor, 1.0f, targetGain);

            // Suavizado entre frames para eliminar musical noise
            float gainAlpha = juce::jmap(smoothAmt, 0.0f, 1.0f, 0.20f, 0.72f);
            float g = st.prevGain[b] * gainAlpha + targetGain * (1.0f - gainAlpha);
            st.prevGain[b] = g;

            st.fftData[2 * b] = re * g;
            st.fftData[2 * b + 1] = im * g;
            avgGain += g;
        }

        avgGain /= static_cast<float>(numBins);
        const float dbRed = juce::Decibels::gainToDecibels(juce::jlimit(0.001f, 1.0f, avgGain));
        frameReductionSum += dbRed;
        frameCount++;

        // FFT inversa
        forwardFFT.performRealOnlyInverseTransform(st.fftData.data());
        window.multiplyWithWindowingTable(st.fftData.data(), fftSize);

        // Acumular en buffer de salida (OLA)
        for (int i = 0; i < fftSize; ++i)
        {
            int idx = (st.accumReadPos + i) % fftSize;
            st.outputAccum[idx] += st.fftData[i];
        }
    }

    double sr = 48000.0;
    int channels = 2;
    float colaScale = 1.5f;
    float noiseFloorDb = -65.0f;
    float currentReductionDb = 0.0f;

    juce::dsp::FFT forwardFFT;
    juce::dsp::WindowingFunction<float> window;

    std::vector<ChannelState> channelStates;
    juce::AudioBuffer<float> dryBuffer;

    std::atomic<bool> captureRequested{ false };
    std::atomic<bool> clearRequested{ false };

    using Filter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
    Filter hpf, vocalFocusEq;
};
