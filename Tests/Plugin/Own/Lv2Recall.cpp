// Writes Kalibre Test Plugin's LV2 bundle files (0199 layer 7, piece 4): the
// library loaded, and asked through an extension of its own to write them
// beside itself.
#include <cstdio>
#include <dlfcn.h>

extern "C"
{
#include "lv2/core/lv2.h"
}

int main (int argc, char** argv)
{
    if (argc != 2) { std::fprintf (stderr, "usage: KalibreLv2Recall <the plug-in's library>\n"); return 1; }
    void* library = dlopen (argv[1], RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) { std::fprintf (stderr, "%s\n", dlerror()); return 1; }
    auto descriptorOf = (LV2_Descriptor_Function) dlsym (library, "lv2_descriptor");
    const auto* d = descriptorOf != nullptr ? descriptorOf (0) : nullptr;
    struct Recall { int (*doRecall) (const char*); };
    const auto* recall = d != nullptr ? (const Recall*) d->extension_data ("urn:kalibre:test-plugin:write-bundle") : nullptr;
    if (recall == nullptr) { std::fprintf (stderr, "no bundle writer in %s\n", argv[1]); return 1; }
    return recall->doRecall (argv[1]);
}
