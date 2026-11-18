# Brew suite research

`airwindows_render.cpp` renders a dry clip through one Airwindows effect offline, so effects can be auditioned
before they are built into MusicBrew. It compiles an effect's LinuxVST source against a small VST2-style shim
(the one in Adin's Plugsalot repo, `plugin/shims/vst2/audioeffectx.h`):

    g++ -O2 -std=c++17 -I<shim dir> -I<effect dir> -include <Name>.h -DPLUG=<Name> \
        airwindows_render.cpp <Name>.cpp <Name>Proc.cpp -o <Name>
    ./<Name> --names                          # list parameters and defaults
    ./<Name> dry.f32 wet.f32 3=1.0            # 48 kHz stereo float32 in/out; set parameter 3 to 1.0

`reverbs.json` lists the 20 reverbs auditioned in `preview/reverbs/`, their controls and a tail measurement.
Airwindows is MIT licensed (Chris Johnson, airwindows.com).
