/*
    LadspaAbi - the LADSPA plug-in standard's interface, as a plug-in's
    library gives it (version 1.1), written out here in Kalibre's own words
    from the standard's published layout, so Kalibre's own LADSPA hosting
    (LadspaHost) and its test plug-in build without the SDK's header, on the
    Mac too (stage 6, decision 0199 layer 4). The names are the standard's,
    so code reads as the standard's own examples do.
*/
#pragma once

extern "C"
{
typedef float LADSPA_Data;

typedef int LADSPA_Properties;
#define LADSPA_PROPERTY_REALTIME        0x1
#define LADSPA_PROPERTY_INPLACE_BROKEN  0x2
#define LADSPA_PROPERTY_HARD_RT_CAPABLE 0x4

typedef int LADSPA_PortDescriptor;
#define LADSPA_PORT_INPUT   0x1
#define LADSPA_PORT_OUTPUT  0x2
#define LADSPA_PORT_CONTROL 0x4
#define LADSPA_PORT_AUDIO   0x8

typedef int LADSPA_PortRangeHintDescriptor;
#define LADSPA_HINT_BOUNDED_BELOW 0x1
#define LADSPA_HINT_BOUNDED_ABOVE 0x2
#define LADSPA_HINT_TOGGLED       0x4
#define LADSPA_HINT_SAMPLE_RATE   0x8
#define LADSPA_HINT_LOGARITHMIC   0x10
#define LADSPA_HINT_INTEGER       0x20
#define LADSPA_HINT_DEFAULT_MASK    0x3C0
#define LADSPA_HINT_DEFAULT_NONE    0x0
#define LADSPA_HINT_DEFAULT_MINIMUM 0x40
#define LADSPA_HINT_DEFAULT_LOW     0x80
#define LADSPA_HINT_DEFAULT_MIDDLE  0xC0
#define LADSPA_HINT_DEFAULT_HIGH    0x100
#define LADSPA_HINT_DEFAULT_MAXIMUM 0x140
#define LADSPA_HINT_DEFAULT_0       0x200
#define LADSPA_HINT_DEFAULT_1       0x240
#define LADSPA_HINT_DEFAULT_100     0x280
#define LADSPA_HINT_DEFAULT_440     0x2C0

typedef struct _LADSPA_PortRangeHint
{
    LADSPA_PortRangeHintDescriptor HintDescriptor;
    LADSPA_Data LowerBound;
    LADSPA_Data UpperBound;
} LADSPA_PortRangeHint;

typedef void* LADSPA_Handle;

typedef struct _LADSPA_Descriptor
{
    unsigned long UniqueID;
    const char* Label;
    LADSPA_Properties Properties;
    const char* Name;
    const char* Maker;
    const char* Copyright;
    unsigned long PortCount;
    const LADSPA_PortDescriptor* PortDescriptors;
    const char* const* PortNames;
    const LADSPA_PortRangeHint* PortRangeHints;
    void* ImplementationData;
    LADSPA_Handle (*instantiate) (const struct _LADSPA_Descriptor*, unsigned long SampleRate);
    void (*connect_port) (LADSPA_Handle, unsigned long Port, LADSPA_Data* DataLocation);
    void (*activate) (LADSPA_Handle);
    void (*run) (LADSPA_Handle, unsigned long SampleCount);
    void (*run_adding) (LADSPA_Handle, unsigned long SampleCount);
    void (*set_run_adding_gain) (LADSPA_Handle, LADSPA_Data Gain);
    void (*deactivate) (LADSPA_Handle);
    void (*cleanup) (LADSPA_Handle);
} LADSPA_Descriptor;

typedef const LADSPA_Descriptor* (*LADSPA_Descriptor_Function) (unsigned long Index);
}

#define LADSPA_VERSION "1.1"

namespace kal::ladspa::hint
{
inline bool hasDefault (int d) { return (d & LADSPA_HINT_DEFAULT_MASK) != 0; }
inline bool isDefault (int d, int which) { return (d & LADSPA_HINT_DEFAULT_MASK) == which; }
} // namespace kal::ladspa::hint
