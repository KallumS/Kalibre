/*
    kf::audio::ADSR - a straight-line attack, decay, sustain and release
    envelope (docs/framework/envelope.md). Written for Kalibre (decision 0201).

    Each stage moves the level by a fixed step a sample: the stage's distance
    (attack 0 to 1, decay 1 to the sustain level, release from wherever the
    level is when the note ends, to 0) over its time in samples, worked out in
    double and kept as a float, and the level kept as a float. A stage of no
    time is skipped. That arithmetic is what Kalibre's sound has always had,
    held to its kept samples, bit for bit, by Tests/App/TestOwnSoundTypes.cpp.
    Changing the times mid-note keeps the level and moves on from a stage that
    no longer has a step.

    Either buffer kind can take it (anything with clear, applyGain,
    getNumChannels and getWritePointer). On the audio thread: no allocation,
    no lock.
*/

#pragma once

namespace kf::audio
{

class ADSR
{
public:
    struct Parameters
    {
        Parameters() = default;
        Parameters (float attackSeconds, float decaySeconds, float sustainLevel, float releaseSeconds)
            : attack (attackSeconds), decay (decaySeconds), sustain (sustainLevel), release (releaseSeconds) {}
        float attack = 0.1f, decay = 0.1f, sustain = 1.0f, release = 0.1f;
    };

    ADSR() { updateSteps(); }

    void setParameters (const Parameters& p)            { params = p; updateSteps(); }
    const Parameters& getParameters() const noexcept    { return params; }
    void setSampleRate (double rate) noexcept           { sampleRate = rate; }
    bool isActive() const noexcept                      { return stage != Stage::off; }

    void reset() noexcept
    {
        stage = Stage::off;
        level = 0.0f;
    }

    void noteOn() noexcept
    {
        if (has (attackStep))     stage = Stage::rising;                          // from the level it's at
        else if (has (decayStep)) { level = 1.0f; stage = Stage::falling; }
        else                      { level = params.sustain; stage = Stage::holding; }
    }

    void noteOff() noexcept
    {
        if (stage == Stage::off) return;
        if (params.release <= 0.0f) { reset(); return; }
        releaseStep = stepFor (level, params.release);
        stage = Stage::ending;
    }

    float getNextSample() noexcept
    {
        switch (stage)
        {
            case Stage::off:
                return 0.0f;
            case Stage::rising:
                level += attackStep;
                if (level >= 1.0f) { level = 1.0f; leave(); }
                break;
            case Stage::falling:
                level -= decayStep;
                if (level <= params.sustain) { level = params.sustain; leave(); }
                break;
            case Stage::holding:
                level = params.sustain;
                break;
            case Stage::ending:
                level -= releaseStep;
                if (level <= 0.0f) leave();
                break;
        }
        return level;
    }

    template <typename Buffer>
    void applyEnvelopeToBuffer (Buffer& buffer, int start, int count)
    {
        if (stage == Stage::off)     { buffer.clear (start, count); return; }
        if (stage == Stage::holding) { buffer.applyGain (start, count, params.sustain); return; }

        const int channels = buffer.getNumChannels();
        for (int n = start; n < start + count; ++n)
        {
            const float gain = getNextSample();
            for (int c = 0; c < channels; ++c)
                buffer.getWritePointer (c)[n] *= gain;
        }
    }

private:
    enum class Stage { off, rising, falling, holding, ending };

    static bool has (float step) noexcept { return step > 0.0f; }

    // How far a sample moves the level: the distance over the time in samples (none: no time).
    float stepFor (float distance, float seconds) const noexcept
    {
        return seconds > 0.0f ? static_cast<float> (distance / (seconds * sampleRate)) : 0.0f;
    }

    void updateSteps() noexcept
    {
        attackStep  = stepFor (1.0f, params.attack);
        decayStep   = stepFor (1.0f - params.sustain, params.decay);
        releaseStep = stepFor (params.sustain, params.release);

        const bool stuck = (stage == Stage::rising && ! has (attackStep))
                        || (stage == Stage::falling && (! has (decayStep) || level <= params.sustain))
                        || (stage == Stage::ending && ! has (releaseStep));
        if (stuck) leave();
    }

    // The stage after this one.
    void leave() noexcept
    {
        switch (stage)
        {
            case Stage::rising:  stage = has (decayStep) ? Stage::falling : Stage::holding; break;
            case Stage::falling: stage = Stage::holding; break;
            case Stage::ending:  reset(); break;
            default: break;
        }
    }

    Parameters params;
    double sampleRate = 44100.0;
    Stage stage = Stage::off;
    float level = 0.0f, attackStep = 0.0f, decayStep = 0.0f, releaseStep = 0.0f;
};

} // namespace kf::audio
