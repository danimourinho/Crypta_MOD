// Crypta for MOD: the LV2 shell around the DSP in Crypta.hpp.
//
// A port of Crypta by Yves Vogl / Basilica Audio (https://github.com/basilica-audio/Crypta).
// Licensed under the GNU AGPL v3, like the original.
#include "DistrhoPlugin.hpp"
#include "extra/ScopedDenormalDisable.hpp"

#include "Crypta.hpp"
#include "LevelMeter.hpp"

START_NAMESPACE_DISTRHO

using namespace crypta;

class CryptaPlugin : public Plugin
{
public:
    CryptaPlugin() : Plugin(kParameterCount, 0, 1)
    {
        for (int i = 0; i < kBypass; ++i)
            fValues[i] = kParameters[i].initial;
        fValues[kBypass] = 0.0f;
        fCrypta.prepare(getSampleRate());
    }

protected:
    const char* getLabel()       const override { return "Crypta"; }
    const char* getDescription() const override { return "Three-band bass processor. A MOD port of Crypta by Yves Vogl / Basilica Audio."; }
    const char* getMaker()       const override { return DISTRHO_PLUGIN_BRAND; }
    const char* getHomePage()    const override { return "https://github.com/basilica-audio/Crypta"; }
    const char* getLicense()     const override { return "http://spdx.org/licenses/AGPL-3.0-only.html"; }
    uint32_t    getVersion()     const override { return d_version(1, 3, 0); }
    int64_t     getUniqueId()    const override { return d_cconst('C', 'r', 'p', 't'); }

    void initParameter(uint32_t index, Parameter& parameter) override
    {
        if (index == kBypass) {
            parameter.initDesignation(kParameterDesignationBypass);
            return;
        }

        const ParameterInfo& info = kParameters[index];
        parameter.name = info.name;
        parameter.symbol = info.symbol;
        parameter.unit = info.unit;
        parameter.groupId = info.group;
        parameter.ranges.min = info.minimum;
        parameter.ranges.max = info.maximum;
        parameter.ranges.def = info.initial;

        parameter.hints = info.kind == kMeter ? kParameterIsOutput : kParameterIsAutomatable;
        if (info.kind == kLogarithmic)
            parameter.hints |= kParameterIsLogarithmic;
        if (info.kind == kToggle)
            parameter.hints |= kParameterIsInteger | kParameterIsBoolean;
        if (info.kind == kChoice) {
            parameter.hints |= kParameterIsInteger;
            const int count = (int)info.maximum + 1;
            ParameterEnumerationValue* const values = new ParameterEnumerationValue[count];
            for (int i = 0; i < count; ++i) {
                values[i].label = info.options[i];
                values[i].value = (float)i;
            }
            parameter.enumValues.count = count;
            parameter.enumValues.restrictedMode = true;
            parameter.enumValues.values = values;       // now DPF's to delete
        }
    }

    void initPortGroup(uint32_t groupId, PortGroup& group) override
    {
        if (groupId >= (uint32_t)kGroupCount)
            return;
        group.name = kGroupNames[groupId];
        group.symbol = String("group_") + String(groupId + 1);
    }

    void initState(uint32_t, State& state) override
    {
        state.hints = kStateIsFilenamePath;
        state.key = kImpulseKey;
        state.label = "Custom IR";
        state.description = "WAV or AIFF file for the Custom IR cabinet";
    }

    // Called off the audio thread: by the host's worker, or while a pedalboard loads.
    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, kImpulseKey) != 0)
            return;
        Impulse impulse;
        if (!readImpulseFile(value, impulse))
            return;                     // keep what's loaded
        fCrypta.setCustomCabinet(impulse);
        fImpulse = impulse;
    }

    float getParameterValue(uint32_t index) const override
    {
        switch (index) {
        case kInputLevel:    return fInputMeter.reading();
        case kOutputLevel:   return fOutputMeter.reading();
        case kGateReduction: return fGateMeter.reading();
        case kCompReduction: return fCompMeter.reading();
        default:             return fValues[index];
        }
    }

    void setParameterValue(uint32_t index, float value) override
    {
        fValues[index] = value;
        fChanged = true;
    }

    void sampleRateChanged(double sampleRate) override
    {
        fCrypta.prepare(sampleRate);
        if (!fImpulse.samples.empty())
            fCrypta.setCustomCabinet(fImpulse);
    }

    void activate() override
    {
        for (LevelMeter* meter : { &fInputMeter, &fOutputMeter, &fGateMeter, &fCompMeter }) {
            meter->prepare(getSampleRate());
            meter->reset();
        }
        fFresh = true;
    }

    void run(const float** inputs, float** outputs, uint32_t frames) override
    {
        const ScopedDenormalDisable noDenormals;

        if (fChanged || fFresh)
            fCrypta.configure(fValues);
        if (fFresh)                     // the host's settings only arrive with the first run()
            fCrypta.reset();
        fChanged = fFresh = false;

        for (uint32_t done = 0; done < frames;) {
            const int n = (int)std::min(frames - done, (uint32_t)kMaxBlock);
            fCrypta.process(inputs[0] + done, outputs[0] + done, n);

            fInputMeter.feed(fastGainToDb(fCrypta.inputPeak() + 1.0e-6f), n);
            fOutputMeter.feed(fastGainToDb(fCrypta.outputPeak() + 1.0e-6f), n);
            fGateMeter.feed(fCrypta.gateReductionDb(), n);
            fCompMeter.feed(fCrypta.compReductionDb(), n);
            done += n;
        }
    }

private:
    static constexpr const char* kImpulseKey = "impulse";

    Crypta fCrypta;
    Impulse fImpulse;                   // the loaded file, in case the sample rate changes
    LevelMeter fInputMeter { -60.0f, 6.0f }, fOutputMeter { -60.0f, 6.0f };
    LevelMeter fGateMeter { 0.0f, 20.0f }, fCompMeter { 0.0f, 20.0f };
    float fValues[kParameterCount];
    bool fChanged = true, fFresh = true;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CryptaPlugin)
};

Plugin* createPlugin() { return new CryptaPlugin(); }

END_NAMESPACE_DISTRHO
