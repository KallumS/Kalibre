/*
    kf::audio::ADSR - an attack, decay, sustain and release envelope, Kalibre's
    own (stage 6, decision 0199, layer 7, piece 5a). docs/framework/envelope.md.

    JUCE's ADSR, sum for sum: each rate worked out as JUCE works it (a float
    distance over the time in seconds times the rate, in double, then made a
    float), each sample's step and the moves between stages as JUCE's, so the
    same notes give the same samples, bit for bit (proved against JUCE's in
    Tests/App/TestOwnSoundTypes.cpp). A buffer of either kind (JUCE's or
    kf::audio::Buffer) can have it applied.

    Pure: no JUCE. On the audio thread: no allocation, no lock.
*/

#pragma once

namespace kf::audio
{

class ADSR
{
public:
    ADSR() { recalculateRates(); }

    struct Parameters
    {
        Parameters() = default;
        Parameters (float attackTimeSeconds, float decayTimeSeconds, float sustainLevel, float releaseTimeSeconds)
            : attack (attackTimeSeconds), decay (decayTimeSeconds), sustain (sustainLevel), release (releaseTimeSeconds) {}
        float attack = 0.1f, decay = 0.1f, sustain = 1.0f, release = 0.1f;
    };

    void setParameters (const Parameters& newParameters)
    {
        parameters = newParameters;
        recalculateRates();
    }

    const Parameters& getParameters() const noexcept { return parameters; }
    bool isActive() const noexcept { return state != State::idle; }
    void setSampleRate (double newSampleRate) noexcept { sampleRate = newSampleRate; }

    void reset() noexcept
    {
        envelopeVal = 0.0f;
        state = State::idle;
    }

    void noteOn() noexcept
    {
        if (attackRate > 0.0f)
        {
            state = State::attack;
        }
        else if (decayRate > 0.0f)
        {
            envelopeVal = 1.0f;
            state = State::decay;
        }
        else
        {
            envelopeVal = parameters.sustain;
            state = State::sustain;
        }
    }

    void noteOff() noexcept
    {
        if (state != State::idle)
        {
            if (parameters.release > 0.0f)
            {
                releaseRate = (float) (envelopeVal / (parameters.release * sampleRate));
                state = State::release;
            }
            else
            {
                reset();
            }
        }
    }

    float getNextSample() noexcept
    {
        switch (state)
        {
            case State::idle:
                return 0.0f;

            case State::attack:
                envelopeVal += attackRate;
                if (envelopeVal >= 1.0f)
                {
                    envelopeVal = 1.0f;
                    goToNextState();
                }
                break;

            case State::decay:
                envelopeVal -= decayRate;
                if (envelopeVal <= parameters.sustain)
                {
                    envelopeVal = parameters.sustain;
                    goToNextState();
                }
                break;

            case State::sustain:
                envelopeVal = parameters.sustain;
                break;

            case State::release:
                envelopeVal -= releaseRate;
                if (envelopeVal <= 0.0f)
                    goToNextState();
                break;
        }

        return envelopeVal;
    }

    // To a buffer of either kind: clear(start, n), applyGain(start, n, g), getNumChannels, getWritePointer.
    template <typename Buffer>
    void applyEnvelopeToBuffer (Buffer& buffer, int startSample, int numSamples)
    {
        if (state == State::idle)
        {
            buffer.clear (startSample, numSamples);
            return;
        }

        if (state == State::sustain)
        {
            buffer.applyGain (startSample, numSamples, parameters.sustain);
            return;
        }

        const auto numChannels = buffer.getNumChannels();

        while (--numSamples >= 0)
        {
            const auto env = getNextSample();
            for (int i = 0; i < numChannels; ++i)
                buffer.getWritePointer (i)[startSample] *= env;
            ++startSample;
        }
    }

private:
    void recalculateRates() noexcept
    {
        const auto getRate = [] (float distance, float timeInSeconds, double sr)
        {
            return timeInSeconds > 0.0f ? (float) (distance / (timeInSeconds * sr)) : -1.0f;
        };

        attackRate  = getRate (1.0f, parameters.attack, sampleRate);
        decayRate   = getRate (1.0f - parameters.sustain, parameters.decay, sampleRate);
        releaseRate = getRate (parameters.sustain, parameters.release, sampleRate);

        if ((state == State::attack && attackRate <= 0.0f)
            || (state == State::decay && (decayRate <= 0.0f || envelopeVal <= parameters.sustain))
            || (state == State::release && releaseRate <= 0.0f))
        {
            goToNextState();
        }
    }

    void goToNextState() noexcept
    {
        if (state == State::attack)
        {
            state = decayRate > 0.0f ? State::decay : State::sustain;
            return;
        }

        if (state == State::decay)
        {
            state = State::sustain;
            return;
        }

        if (state == State::release)
            reset();
    }

    enum class State { idle, attack, decay, sustain, release };
    State state = State::idle;
    Parameters parameters;
    double sampleRate = 44100.0;
    float envelopeVal = 0.0f, attackRate = 0.0f, decayRate = 0.0f, releaseRate = 0.0f;
};

} // namespace kf::audio
